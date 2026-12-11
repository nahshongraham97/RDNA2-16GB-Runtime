# SPDX-License-Identifier: MIT
"""Validate prepared ZIP bytes and provenance without executing the runtime."""
import argparse
import datetime
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import zipfile

NATIVE = ('llama-server.exe', 'llama-server-impl.dll', 'llama-cli.exe', 'llama-cli-impl.dll',
          'llama-common.dll', 'llama.dll', 'mtmd.dll', 'ggml.dll', 'ggml-base.dll',
          'ggml-cpu.dll', 'ggml-hip.dll')


def validate_owner_accepted_gate(gate):
    authorization = gate.get('owner_authorization')
    date = gate.get('owner_authorization_date')
    scope = gate.get('scope')
    limitations = gate.get('limitations')
    if not isinstance(authorization, str) or not authorization.strip():
        raise ValueError('owner_accepted gate requires owner_authorization text')
    if not isinstance(date, str) or not re.fullmatch(r'\d{4}-\d{2}-\d{2}', date):
        raise ValueError('owner_accepted gate requires owner_authorization_date (YYYY-MM-DD)')
    try:
        datetime.date.fromisoformat(date)
    except ValueError as exc:
        raise ValueError('Invalid owner_authorization_date') from exc
    if not isinstance(scope, str) or not scope.strip():
        raise ValueError('owner_accepted gate requires an explicit scope')
    if (not isinstance(limitations, list) or not limitations or
            any(not isinstance(item, str) or not item.strip() for item in limitations)):
        raise ValueError('owner_accepted gate requires non-empty limitations')
    if gate.get('strict_storage_gate_passed') is not False:
        raise ValueError('owner_accepted gate must explicitly retain strict_storage_gate_passed=false')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('archive')
    ap.add_argument('--source-commit')
    ap.add_argument('--allow-pending', action='store_true')
    a = ap.parse_args()
    p = Path(a.archive)
    h = hashlib.sha256()
    with p.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    digest = h.hexdigest()
    expected = p.with_name(p.name + '.sha256').read_text().split()
    if expected != [digest, p.name]:
        raise ValueError('External ZIP checksum mismatch')
    with zipfile.ZipFile(p) as z:
        files = z.namelist()
        if len(files) != len(set(n.casefold() for n in files)):
            raise ValueError('Duplicate/case-colliding ZIP paths')
        for n in files:
            q = PurePosixPath(n)
            if q.is_absolute() or '..' in q.parts or '\\' in n or ':' in n:
                raise ValueError('Unsafe ZIP path: ' + n)
            if re.search(r'(^|/)(tests?|benchmarks?|historical)(/|[.-])', n, re.I) or n.lower().endswith('.gguf'):
                raise ValueError('Forbidden package content: ' + n)
        manifest = json.loads(z.read('package-manifest.json'))
        provenance = json.loads(z.read('build-provenance.json'))
        if manifest['schema'] != 1 or manifest['release'] != 'v0.2.3-HIP-Runtime':
            raise ValueError('Unexpected release/schema')
        if provenance['release'] != manifest['release'] or provenance['release_commit'] != manifest['packaging_source_commit']:
            raise ValueError('Provenance identity mismatch')
        if a.source_commit and manifest['packaging_source_commit'] != a.source_commit.lower():
            raise ValueError('Packaging source commit mismatch')
        if not re.fullmatch('[a-f0-9]{40}', manifest['packaging_source_commit']):
            raise ValueError('Invalid packaging source commit')
        for key in ('build_source_commit', 'embedded_build_commit'):
            if not re.fullmatch('[a-f0-9]{40}', str(provenance.get(key, '')).lower()):
                raise ValueError('Invalid receipt-derived ' + key)
        if (not isinstance(provenance.get('embedded_build_identifier'), str) or
                not provenance['embedded_build_identifier'].strip() or
                not isinstance(provenance.get('embedded_build_dirty'), bool) or
                not isinstance(provenance.get('embedded_build_number'), int) or
                not isinstance(provenance.get('native_version'), str) or
                not provenance['native_version'].strip()):
            raise ValueError('Incomplete receipt-derived native build provenance')
        if not re.fullmatch('[a-f0-9]{64}', str(provenance.get('baseline_build_receipt_sha256', ''))):
            raise ValueError('Missing or invalid final build receipt hash')
        baseline = provenance.get('baseline_artifacts')
        if not isinstance(baseline, list) or len(baseline) != len(NATIVE):
            raise ValueError('Provenance must enumerate all eleven native baseline artifacts')
        baseline_by_name = {}
        for row in baseline:
            name = row.get('name') if isinstance(row, dict) else None
            if name in baseline_by_name or name not in NATIVE:
                raise ValueError('Duplicate or unexpected native baseline artifact: ' + str(name))
            if (not isinstance(row.get('bytes'), int) or row['bytes'] <= 0 or
                    not re.fullmatch('[a-f0-9]{64}', str(row.get('sha256', '')).lower())):
                raise ValueError('Invalid native baseline artifact fingerprint: ' + name)
            baseline_by_name[name] = row
        if set(baseline_by_name) != set(NATIVE):
            raise ValueError('Native baseline artifact set is incomplete')
        gate_receipt = provenance['release_gate']
        if gate_receipt.get('build_source_commit', '').lower() != provenance['build_source_commit'].lower():
            raise ValueError('Release gate and build receipt source commits differ')
        gate = gate_receipt.get('status')
        if gate == 'owner_accepted':
            validate_owner_accepted_gate(gate_receipt)
        elif gate == 'passed':
            if gate_receipt.get('strict_storage_gate_passed') is not True:
                raise ValueError('A passed release gate must explicitly pass the strict storage gate')
        elif gate != 'pending' or not a.allow_pending:
            raise ValueError('Publication gate is neither passed nor explicitly owner-accepted')
        if gate in ('passed', 'owner_accepted') and provenance.get('packaging_source_dirty', True):
            raise ValueError('Accepted package has uncommitted packaging inputs')
        if 'GGML_CUDA_DISABLE_GRAPHS' in json.loads(z.read('config/runtime-env.json'))['environment']:
            raise ValueError('Stale package graph-disable override retained')
        rows = manifest['files']
        paths = [r['path'] for r in rows]
        if len(set(paths)) != len(rows) or set(files) != set(paths) | {'package-manifest.json'}:
            raise ValueError('Manifest does not exactly cover archive contents')
        bypath = {row['path']: row for row in rows}
        for name, row in baseline_by_name.items():
            packaged = bypath.get('bin/' + name)
            if (packaged is None or packaged['bytes'] != row['bytes'] or
                    packaged['sha256'].lower() != row['sha256'].lower()):
                raise ValueError('Packaged native binary differs from final build receipt: ' + name)
        for row in rows:
            info = z.getinfo(row['path'])
            if info.file_size != row['bytes']:
                raise ValueError('Size mismatch: ' + row['path'])
            filehash = hashlib.sha256()
            with z.open(info) as f:
                for block in iter(lambda: f.read(1024 * 1024), b''):
                    filehash.update(block)
            if filehash.hexdigest() != row['sha256']:
                raise ValueError('Hash mismatch: ' + row['path'])
        licenses = json.loads(z.read('dependency-license-manifest.json'))['licenses']
        for notice in licenses:
            if bypath[notice['notice_file']]['sha256'] != notice['sha256']:
                raise ValueError('License manifest mismatch')
        catalog = json.loads(z.read('presets/models.json'))
        if len(catalog['models']) != 38 or catalog['model_count'] != 38 or manifest['preset_catalog_model_count'] != 38:
            raise ValueError('Expected the release catalog with exactly 38 presets')
        for n in ('Start-RDNA2.cmd', 'Setup-Msty.cmd', 'scripts/msty/Setup-Msty.ps1',
                  'bin/llama-common.dll', 'bin/mtmd.dll', 'bin/llama-cli-impl.dll',
                  'bin/amdhip64_7.dll', 'bin/amd_comgr.dll', 'bin/hiprtc0717.dll',
                  'bin/hiprtc-builtins0717.dll', '.kpack/blas_lib_gfx1030.kpack',
                  'bin/rocblas/library/TensileLibrary_lazy_gfx1030.dat'):
            if n not in bypath:
                raise ValueError('Missing release dependency: ' + n)
    print(json.dumps({'pass': True, 'sha256': digest, 'files': len(files),
                      'release_gate': gate,
                      'strict_storage_gate_passed': gate_receipt.get('strict_storage_gate_passed'),
                      'runtime_or_model_executed': False}))


if __name__ == '__main__':
    main()
