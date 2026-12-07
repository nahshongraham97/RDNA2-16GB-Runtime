/* Conversation compaction constants */
import { CONVERSATION_ID_SEPARATOR } from './stream.constants';

const SUMMARY_PLACEHOLDER = '{{SUMMARY}}';

export const COMPACTION = {
	CONTEXT_TEMPLATE: `This conversation was compacted. Summary of the earlier exchange:\n\n${SUMMARY_PLACEHOLDER}`,
	// Automatic compaction runs before the next model call once exact rendered
	// prompt usage reaches this share of the model's configured context.
	AUTO_TRIGGER_RATIO: 0.85,
	// Keep the compacted working set below this share so a long task can continue
	// through repeated safe-boundary compactions without approaching the limit again.
	AUTO_TARGET_RATIO: 0.4,
	AUTO_SUMMARY_MAX_TOKENS: 8192,
	// Steps a compaction keeps as written: a user message, or an assistant
	// message with its tool results.
	DEFAULT_PRESERVED_STEPS: 10,
	DEFAULT_PROMPT: `Create a source-linked working-state record so this conversation can continue in a smaller context. Use every original message and source-linked archive passage supplied for this compaction; never derive the new record from a prior summary alone.

Use these headings:
## Goal
## Decisions and constraints
## Verified facts and calculations
## Current state
## Open work and next actions
## Dependencies
## Source references and caveats

Preserve exact names, paths, commands, identifiers, numbers, units, calculations, quoted errors, tool outcomes, and caveats that could affect future work. Cite stable archive source IDs for claims drawn from archived evidence. Distinguish verified facts from assumptions and retain uncertainty. If a detail does not fit, cite the exact source ID for retrieval instead of paraphrasing it or omitting its provenance. Do not invent missing details. Return only the working-state record.`,
	// Why the model stops once its output limit cut the answer.
	FINISH_CUT: 'length',
	// Server stream sessions are matched by exact id or by the id::* prefix,
	// so a prefixed identity keeps the summary stream inside the visibility
	// kick and byte-offset resume machinery while the reload probe for the
	// bare conversation id can never reattach it as a chat turn.
	STREAM_ID_PREFIX: `compact${CONVERSATION_ID_SEPARATOR}`,
	SUMMARY_PLACEHOLDER
} as const;
