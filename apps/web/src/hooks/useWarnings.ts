import { useEffect, useRef, useState } from 'react'
import { useSetting } from './useSetting'
import { playWarningSound } from '../lib/warningSound'
import type { Telemetry } from '../types'

const cm = (v: string | undefined): number | null => {
  if (!v || v.toUpperCase() === 'OFF') return null
  const n = Number(v)
  return Number.isFinite(n) ? n : null
}

/**
 * 依「無人機設定」產生即時警告：低空 / 最低巡航高度 / 最高高度 / 地理圍欄 / GPS 訊號中斷。
 * 高度設定單位是公分，遙測高度單位是公尺。
 */
export function useWarnings(telemetry: Telemetry | null, stale: boolean, armed: boolean): string[] {
  const drone = useSetting<Record<string, string>>('droneSettings', {})
  const other = useSetting<Record<string, string>>('otherSettings', {})
  const [warnings, setWarnings] = useState<string[]>([])
  const reachedMin = useRef(false)
  const reachedWarn = useRef(false)
  const lastSound = useRef(0)

  useEffect(() => {
    if (!armed) { reachedMin.current = false; reachedWarn.current = false }
    const out: string[] = []
    const altCm = telemetry?.relative_alt != null ? telemetry.relative_alt * 100 : null

    if (armed && stale && telemetry) out.push('GPS 訊號中斷')

    if (altCm != null && !stale) {
      const lowWarn = cm(drone.lowAltitudeWarning)
      const minCruise = cm(drone.minimumCruisingAltitude)
      const maxCruise = cm(drone.maximumCruisingAltitude)

      // 起飛過程本來就在低空：先到過門檻之後再掉下來才算警告
      if (lowWarn != null) {
        if (altCm >= lowWarn) reachedWarn.current = true
        else if (armed && reachedWarn.current) {
          out.push(`低空警告：高度 ${altCm.toFixed(0)} cm < ${lowWarn} cm`)
          if (Date.now() - lastSound.current > 5000) {
            lastSound.current = Date.now()
            playWarningSound(other.LAWSE, other.sfxVolume)
          }
        }
      }
      if (minCruise != null) {
        if (altCm >= minCruise) reachedMin.current = true
        else if (armed && reachedMin.current) out.push(`低於最低巡航高度 ${minCruise} cm`)
      }
      if (maxCruise != null && altCm > maxCruise) out.push(`超過最高巡航高度 ${maxCruise} cm`)
    }
    if (armed && !stale && altCm == null &&
        [drone.lowAltitudeWarning, drone.minimumCruisingAltitude, drone.maximumCruisingAltitude].some(v => cm(v) != null)) {
      out.push('高度告警暫停：起飛前需有有效高度並按 H 設定基準')
    }

    const fence = cm(drone.geoFenceRadius)
    if (fence != null && telemetry?.distance_home != null && !stale && telemetry.distance_home > fence) {
      out.push(`超出地理圍欄：距離起飛點 ${telemetry.distance_home.toFixed(0)} m > ${fence} m`)
    }

    setWarnings(prev => (prev.join('|') === out.join('|') ? prev : out))
  }, [telemetry, stale, armed, drone, other])

  return warnings
}
