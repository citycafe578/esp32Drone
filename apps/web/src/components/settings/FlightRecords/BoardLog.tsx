import { useState } from 'react'
import { RateTune } from './RateTune'

const header = 't_ms,roll_cd,pitch_cd,gyro_roll_d10,gyro_pitch_d10,sp_roll_d10,sp_pitch_d10,out_roll_d10,out_pitch_d10,throttle,battery_mv'
const headerWithControlAge = `${header},control_age_ms`
const headerWithYaw = `${headerWithControlAge},gyro_yaw_d10,sp_yaw_d10,out_yaw_d10`
const supportedHeaders = [header, headerWithControlAge, headerWithYaw]
const lockReasons: Record<number, string> = {
  1: '地面站發出鎖定指令',
  2: '飛機端控制失聯',
  3: '傾角保護',
}

export function parseBoardLog(csv: string) {
  const lines = csv.split(/\r?\n/).map(line => line.trim())
  const start = lines.findIndex(line => supportedHeaders.includes(line))
  if (start === -1) throw new Error('找不到飛控 CSV 欄位。請選擇從飛機序列埠匯出的紀錄。')
  const hasControlAge = lines[start] !== header
  const yawRates: number[][] | null = lines[start] === headerWithYaw ? [] : null
  const columns = lines[start].split(',').length
  const controlAges: number[] = []
  let lock: { time: number; controlAge: number; reason: string } | null = null

  const rows: { time: number; roll: number[]; pitch: number[] }[] = []
  for (const line of lines.slice(start + 1)) {
    if (line === '[LOG] end') break
    if (line.startsWith('[LOCK] ')) {
      const match = /^\[LOCK\] (\d+),(\d+),(\d+)$/.exec(line)
      if (!match || lock) throw new Error('CSV 的鎖定事件格式錯誤。')
      const [, time, controlAge, reason] = match.map(Number)
      if (time > 0xffffffff || controlAge > 0xffffffff) throw new Error('CSV 的鎖定事件時間無效。')
      lock = { time, controlAge, reason: lockReasons[reason] ?? `未知原因 (${reason})` }
      continue
    }
    if (!line || line.startsWith('[')) continue
    const fields = line.split(',')
    const values = fields.map(Number)
    if (fields.length !== columns || fields.some(value => !/^-?\d+$/.test(value.trim())) ||
        !values.every(Number.isSafeInteger) || values[0] < 0 || values[0] > 0xffffffff) {
      throw new Error('CSV 含有無法讀取的取樣。')
    }
    if (hasControlAge) {
      const age = values[11]
      if (age < 0 || age > 0xffffffff) throw new Error('CSV 的控制封包時間無效。')
      controlAges.push(age)
    }
    yawRates?.push(values.slice(12, 15).map(value => value / 10))
    rows.push({
      time: values[0],
      roll: [values[1] / 100, values[3] / 10, values[5] / 10, values[7] / 10],
      // 韌體記錄原始俯仰陀螺儀速率，內環比較時會取負號。
      pitch: [values[2] / 100, -values[4] / 10, values[6] / 10, values[8] / 10],
    })
  }
  if (rows.length < 2 && !lock) throw new Error('至少需要兩筆取樣才能顯示曲線。')
  const times = rows.map(row => (row.time - rows[0].time) >>> 0)
  if (times.some((time, i) => i > 0 && time < times[i - 1]) ||
      (!lock && times[times.length - 1] === 0)) {
    throw new Error('CSV 的取樣時間無效。')
  }
  return {
    rows, times, yawRates, controlAges: hasControlAge ? controlAges : null,
    lock: lock && { ...lock, elapsedMs: rows.length ? Math.max(0, (lock.time - rows[0].time) | 0) : null },
  }
}

function Plot({ name, times, series, lockTime }: {
  name: string
  times: number[]
  series: { values: number[]; color: string }[]
  lockTime?: number | null
}) {
  let low = 0, high = 0
  for (const { values } of series) {
    for (const value of values) { low = Math.min(low, value); high = Math.max(high, value) }
  }
  const duration = Math.max(times[times.length - 1], lockTime ?? 0)
  const x = (time: number) => 48 + 331 * time / duration
  const y = (value: number) => 85 - (value - low) * 72 / (high - low || 1)
  return (
    <figure className="fr-plot">
      <figcaption>{name}</figcaption>
      <svg viewBox="0 0 400 108" role="img" aria-label={name}>
        <line x1="48" x2="379" y1={y(0)} y2={y(0)} stroke="var(--border)" />
        {lockTime != null && <line x1={x(lockTime)} x2={x(lockTime)} y1="8" y2="87"
          stroke="var(--bad)" strokeDasharray="4 3"><title>鎖定時刻</title></line>}
        {series.map(({ values, color }) => (
          <polyline key={color} fill="none" stroke={color} strokeWidth="1.5"
            points={values.map((value, i) => `${x(times[i])},${y(value)}`).join(' ')} />
        ))}
        <text x="44" y="15" textAnchor="end">{high.toFixed(1)}</text>
        {high !== low && <text x="44" y="86" textAnchor="end">{low.toFixed(1)}</text>}
        <text x="48" y="103">0 s</text>
        <text x="379" y="103" textAnchor="end">{(duration / 1000).toFixed(2)} s</text>
      </svg>
    </figure>
  )
}

function RateReport({ rates, times, axis }: { rates: number[][]; times: number[]; axis: string }) {
  let integratedError = 0
  let peakError = 0
  let peakOutput = 0
  for (const [index, rate] of rates.entries()) {
    const [actual, target, output] = rate
    const error = Math.abs(target - actual)
    if (index > 0) {
      const [previousActual, previousTarget] = rates[index - 1]
      const previousError = Math.abs(previousTarget - previousActual)
      integratedError += (previousError + error) / 2 * (times[index] - times[index - 1])
    }
    peakError = Math.max(peakError, error)
    peakOutput = Math.max(peakOutput, Math.abs(output))
  }
  return (
    <section className="fr-plot" aria-label={axis + " 角速度追蹤"}>
      <b>{axis} 角速度追蹤（整段紀錄）</b>
      <ul>
        <li>平均絕對角速度誤差：{(integratedError / times[times.length - 1]).toFixed(1)} °/s</li>
        <li>最大絕對角速度誤差：{peakError.toFixed(1)} °/s</li>
        <li>最大絕對 PID 輸出：{peakOutput.toFixed(1)} µs</li>
      </ul>
    </section>
  )
}

export function BoardLog({ file }: { file: ReturnType<typeof parseBoardLog> & { name: string } }) {
  const [selectedAxis, setAxis] = useState<'roll' | 'pitch' | 'yaw'>('pitch')
  const axis = selectedAxis === 'yaw' && !file.yawRates ? 'pitch' : selectedAxis
  const attitude = axis === 'yaw' ? null : file.rows.map(row => row[axis])
  const rates = attitude?.map(row => row.slice(1)) ?? file.yawRates ?? []
  const measured = '#3ea6ff'
  const target = '#ffb020'
  const hasCurves = file.times.length > 1 && file.times[file.times.length - 1] > 0
  const timeline = { times: file.times, lockTime: file.lock?.elapsedMs }
  return (
    <section className="fr-board">
      <b>{file.name}</b>
      {file.lock && <div role="status">
        鎖定{file.lock.elapsedMs != null ? ` ${(file.lock.elapsedMs / 1000).toFixed(3)} s` : ''}：
        {file.lock.reason}（控制封包距今 {file.lock.controlAge} ms）
      </div>}
      {hasCurves && <>
      <label>軸向 <select value={axis} onChange={e => {
        const value = e.target.value
        if (value === 'roll' || value === 'pitch' || value === 'yaw') setAxis(value)
      }}>
        <option value="roll">橫滾 Roll</option>
        <option value="pitch">俯仰 Pitch</option>
        {file.yawRates && <option value="yaw">偏航 Yaw</option>}
      </select></label>
      <RateReport rates={rates} times={file.times} axis={axis[0].toUpperCase() + axis.slice(1)} />
      <RateTune key={`${file.name}:${axis}`} axis={axis} times={file.times} rates={rates}
        controlAges={file.controlAges} demo={/^simulated[-_]/i.test(file.name)} />
      {attitude && <Plot name="實際角度 (°)" {...timeline} series={[{ values: attitude.map(row => row[0]), color: measured }]} />}
      <Plot name="角速度 (°/s)：藍色實際、橘色目標" {...timeline} series={[
        { values: rates.map(row => row[0]), color: measured },
        { values: rates.map(row => row[1]), color: target },
      ]} />
      <Plot name="角速度 PID 輸出 (µs)" {...timeline} series={[{ values: rates.map(row => row[2]), color: measured }]} />
      {file.controlAges && <Plot name="距上次有效控制封包 (ms)" {...timeline}
        series={[{ values: file.controlAges, color: measured }]} />}
      </>}
    </section>
  )
}
