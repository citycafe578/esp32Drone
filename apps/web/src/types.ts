export interface LatLng {
  lat: number
  lng: number
}

/** 後端解碼 Geohash 之後推送的遙測資料。單位：alt=m、speed=m/s、battery=V、heading=度(0=北,順時針)。 */
export interface Telemetry {
  ts: number
  geohash: string
  lat: number
  lng: number
  accuracy_m: number | null
  heading: number | null
  heading_source: 'sensor' | 'gps' | null
  alt: number | null
  relative_alt?: number | null
  /** 氣壓計估算的相對高度，公尺。資料過期時由來源回報 null。 */
  baro_relative_alt?: number | null
  /** 向下測距所得的離地高度，公尺。 */
  ground_clearance?: number | null
  speed: number | null
  battery: number | null
  sats: number | null
  home: LatLng | null
  distance_home: number | null
}

export interface LinkStatus {
  mode: string
  connected: boolean
  detail: string
  ground_armed?: boolean
  arm_pending?: boolean
  drone_rx_age_ms?: number | null
  drone_armed?: boolean | null
  roll?: number
  pitch?: number
  battery?: number
  drone_calibrating?: boolean
  mpu_calibrated?: boolean | null
  battery_low?: boolean
  battery_critical?: boolean
  /** 飛機最近一次拒絕解鎖的原因：0 無, 1 MPU 未校正, 2 校正中, 3 電池過低, 4 機身沒放平 */
  arm_refused?: number
  /** 訊號品質 %：最近 2 秒收到的遙測封包比例 */
  link_quality?: number | null
  /** 飛機端回報的最長有效控制封包間隔，毫秒。 */
  control_max_gap_ms?: number | null
}

export interface ControlState {
  armed: boolean
  link: LinkStatus
}

export type AlertLevel = 'info' | 'warning' | 'error'

export interface AlertMsg {
  id: number
  level: AlertLevel
  message: string
  ts: number
}

export interface FlightSummary {
  id: string
  start: number
  duration_s: number
  distance_m: number
  max_alt_m: number | null
  max_dist_home_m: number
}

export interface FlightPoint {
  t: number
  lat: number
  lng: number
  alt: number | null
  heading: number | null
  speed: number | null
}

export interface FlightDetail extends FlightSummary {
  points: FlightPoint[]
}

export interface AllSettings {
  joystickIndex: number
  axisMapping: Record<string, number | null>
  btnMapping: Record<string, number | null>
  otherSettings: Record<string, string>
  droneSettings: Record<string, string>
  waypoints: LatLng[]
}
