import { API_MEMORY_ARCHIVE } from '#lib/constants/api-endpoints.constants.ts';
import { apiPost } from '#lib/utils/api-fetch.ts';

export interface MemoryArchiveHit {
	byte_offset: number;
	branch_id: string;
	kind: string;
	role: string;
	source_id: string;
	text: string;
}

interface MemoryArchiveSearchResponse {
	branch_id: string;
	conversation_id: string;
	results: MemoryArchiveHit[];
}

interface MemoryArchiveGetResponse {
	branch_id: string;
	conversation_id: string;
	has_more: boolean;
	next_offset: number;
	source_id: string;
	text: string;
	text_offset: number;
	total_text_bytes: number;
}

export class MemoryArchiveService {
	static async search(
		conversationId: string,
		query: string,
		limit = 4,
		signal?: AbortSignal
	): Promise<MemoryArchiveSearchResponse> {
		return apiPost<MemoryArchiveSearchResponse>(
			API_MEMORY_ARCHIVE.SEARCH,
			{ conversation_id: conversationId, limit, query },
			{ signal }
		);
	}

	static async getText(
		conversationId: string,
		branchId: string,
		sourceId: string,
		offset = 0,
		maxBytes = 12000,
		signal?: AbortSignal
	): Promise<MemoryArchiveGetResponse> {
		return apiPost<MemoryArchiveGetResponse>(
			API_MEMORY_ARCHIVE.GET,
			{
				branch_id: branchId,
				conversation_id: conversationId,
				max_bytes: maxBytes,
				source_id: sourceId,
				text_offset: offset,
				text_only: true
			},
			{ signal }
		);
	}
}
