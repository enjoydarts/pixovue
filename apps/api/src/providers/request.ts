export async function requestText(
  provider: string,
  url: URL | string,
  options: RequestInit,
  maxBytes: number,
  timeoutMs = 8000,
  fetcher: typeof fetch = fetch,
): Promise<string> {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const response = await fetcher(url, {
      ...options,
      method: options.method ?? 'GET',
      redirect: 'manual',
      signal: controller.signal,
    });
    if (!response.ok) throw new Error(`${provider} HTTP ${response.status}`);
    const reader = response.body?.getReader();
    if (!reader) throw new Error(`${provider} response body missing`);
    const decoder = new TextDecoder();
    let size = 0;
    let body = '';
    while (true) {
      const { done, value } = await reader.read();
      if (done) break;
      size += value.byteLength;
      if (size > maxBytes) {
        await reader.cancel();
        throw new Error(`${provider} response too large`);
      }
      body += decoder.decode(value, { stream: true });
    }
    return body + decoder.decode();
  } finally {
    clearTimeout(timer);
  }
}
