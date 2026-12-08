const sounds = import.meta.glob('../sounds/*.mp3', { eager: true, query: '?url', import: 'default' }) as Record<string, string>

export function playWarningSound(selection: string | undefined, volume: string | undefined): HTMLAudioElement | null {
  const number = parseInt(String(selection ?? '').replace(/\D/g, ''), 10) || 1
  const url = sounds[`../sounds/${number}.mp3`]
  if (!url) return null

  const audio = new Audio(url)
  const percent = Number(volume ?? 100)
  audio.volume = Math.min(1, Math.max(0, (Number.isFinite(percent) ? percent : 100) / 100))
  void audio.play().catch(() => undefined)
  return audio
}
