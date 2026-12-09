import { useMemo, useState } from 'react'

const WINDOW_MS = 250
const MIN_STEP = 20
const AXES = {
  pitch: { name: 'Pitch', gain: 'Pitch Rate P', outputLimit: 400 },
  roll: { name: 'Roll', gain: 'Roll Rate P', outputLimit: 400 },
  yaw: { name: 'Yaw', gain: 'Yaw P', outputLimit: 100 },
}

export function measureRateSteps(
  times: number[], rates: number[][], controlAges: number[] | null, axis: keyof typeof AXES,
) {
  const saturationThreshold = AXES[axis].outputLimit - 5
  const steps: { time: number; change: number; overshoot: number; reason?: string }[] = []
  for (let i = 1; i < rates.length; i++) {
    const baseline = rates[i - 1][1]
    const target = rates[i][1]
    const change = target - baseline
    if (Math.abs(change) < MIN_STEP) continue
    let start = i - 1
    while (start > 0 && times[i] - times[start] < 100) start--
    let end = i
    while (end + 1 < rates.length && times[end] - times[i] < WINDOW_MS) end++

    let reason: string | undefined
    let overshoot = 0
    const tolerance = Math.abs(change) * 0.1
    if (times[i] - times[start] < 100 || times[end] - times[i] < WINDOW_MS) {
      reason = '測試時間不足'
    }
    for (let j = start; j <= end && !reason; j++) {
      if (j > start && times[j] - times[j - 1] > 30) reason = '取樣間隔過長'
      else if (controlAges && controlAges[j] > 150) reason = '控制封包年齡超過 150 ms'
      else if (Math.abs(rates[j][2]) >= saturationThreshold) reason = 'PID 輸出接近上限'
      else if (j < i && (Math.abs(rates[j][1] - baseline) > tolerance ||
          Math.abs(rates[j][0] - baseline) > Math.max(3, tolerance))) reason = '動作前未穩定'
      else if (j >= i && Math.abs(rates[j][1] - target) > tolerance) reason = '目標未保持穩定'
      else if (j >= i) overshoot = Math.max(overshoot, (rates[j][0] - target) / change * 100)
    }
    steps.push({ time: times[i], change, overshoot, reason })
    if (!reason) i = end
  }
  return steps
}

export function RateTune({ times, rates, controlAges, demo, axis }: {
  times: number[]
  rates: number[][]
  controlAges: number[] | null
  demo: boolean
  axis: keyof typeof AXES
}) {
  const [kp, setKp] = useState('')
  const [confirmed, setConfirmed] = useState(false)
  const { name, gain } = AXES[axis]
  const steps = useMemo(() => measureRateSteps(times, rates, controlAges, axis), [times, rates, controlAges, axis])
  const usable = steps.filter(step => !step.reason)
  const repeatedOvershoot = usable.length >= 3 && usable.some(step => step.change > 0) &&
    usable.some(step => step.change < 0) && usable.every(step => step.overshoot >= 15)
  const baseline = Number(kp)
  const candidate = Math.round(baseline * 0.95 * 1000) / 1000
  let guidance = '目前沒有足夠一致的超調資料可提供候選值。'
  if (demo) guidance = '模擬檔只用來驗證片段辨識。'
  else if (!controlAges) guidance = '缺少控制封包年齡，無法篩除失聯片段。'
  else if (repeatedOvershoot) {
    guidance = confirmed && Number.isFinite(baseline) && candidate > 0 && candidate < baseline
      ? `雙向測試都出現超調。候選 ${gain} 為 ${candidate.toFixed(3)}，可落地後試用並以相同操作比較。`
      : '測到一致超調。請輸入該次的 P，並確認沒有馬達限幅後再產生候選值。'
  }

  return (
    <details className="fr-plot">
      <summary>{name} 離線調參建議</summary>
      <p>採用 {usable.length} 段，排除 {steps.length - usable.length} 段。{guidance}</p>
      {steps.length > 0 && <ul>{steps.map(step => (
        <li key={step.time}>
          {(step.time / 1000).toFixed(3)} s，目標變動 {step.change.toFixed(1)} °/s，
          {step.reason ?? `超調 ${step.overshoot.toFixed(1)}%`}
        </li>
      ))}</ul>}
      {!demo && controlAges && repeatedOvershoot && <>
        <label> 該次 {gain} <input type="number" min="0" step="0.001"
          value={kp} onChange={e => setKp(e.target.value)} /></label>
        <label><input type="checkbox" checked={confirmed} onChange={e => setConfirmed(e.target.checked)} />
          已用其他量測確認是實飛資料，測試片段沒有馬達限幅</label>
      </>}
    </details>
  )
}
