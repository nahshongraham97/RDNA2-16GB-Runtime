function _mstyDurableChatHeaders(providerKind, source, originalHeaders) {
  if (providerKind !== "llamacpp") return originalHeaders;
  const conversationId = source?.conversationId;
  const chatSplitId = source?.chatSplitId;
  if (typeof conversationId !== "string" || typeof chatSplitId !== "string" || !conversationId.trim() || !chatSplitId.trim()) return originalHeaders;
  const identity = conversationId + ":" + chatSplitId;
  if (identity.length > 1024 || /[^\x21-\x7e]/.test(identity)) throw new Error("The saved local conversation identity is invalid");
  const next = originalHeaders && typeof originalHeaders.entries === "function"
    ? Object.fromEntries(originalHeaders.entries()) : { ...originalHeaders };
  for (const key of Object.keys(next)) if (key.toLowerCase() === "x-conversation-id") delete next[key];
  next["X-Conversation-Id"] = identity;
  return next;
}
