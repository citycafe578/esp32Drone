"""控制工作階段：把前端的搖桿訊號轉成穩定的上行封包，並負責軟體端安全邏輯。

* 以固定頻率 (預設 25Hz) 送出最新狀態，與前端送訊號的頻率脫鉤。
* 解鎖前油門必須在最低點；按下緊急停止立即鎖定。
* 控制訊號中斷 (瀏覽器關閉 / 搖桿拔除 / 網路斷線) 時自動鎖定並送中立值。
"""
from __future__ import annotations

import threading
import time
from dataclasses import replace
from typing import Callable

import protocol
from link import LinkManager

STALE_AFTER_S = 0.5


class ControlSession:
    def __init__(self, links: LinkManager, emit: Callable[[str, dict], None], rate_hz: float = 25.0):
        self._links = links
        self._emit = emit
        self._period = 1.0 / rate_hz
        self._lock = threading.Lock()
        self._state = protocol.ControlState.neutral()
        self._last_signal = 0.0
        self._prev_start = 0
        self._prev_estop = 0
        self.armed = False
        self._arm_attempt = None
        self._armed_at = 0.0
        self._last_batt_alert = 0.0
        self._last_report = 0.0
        self._last_reported_armed: bool | None = None
        threading.Thread(target=self._loop, daemon=True, name='control-loop').start()

    # ── 來自前端 ───────────────────────────────────────────────────
    def update(self, signal: dict) -> None:
        st = protocol.ControlState.from_signal(signal or {})
        with self._lock:
            self._state = st
            self._last_signal = time.monotonic()
            start_edge = st.start_up and not self._prev_start
            estop_edge = st.emergency_stop and not self._prev_estop
            self._prev_start, self._prev_estop = st.start_up, st.emergency_stop

        if estop_edge:
            self._disarm('緊急停止', level='warning')
        elif start_edge and not self.armed:
            self._try_arm(st)

    def _try_arm(self, st: protocol.ControlState) -> None:
        link = self._links.link
        if not link.connected:
            self._alert('無法解鎖：尚未連線到地面站', 'error')
        elif st.throttle > protocol.ARM_MAX_THROTTLE:
            self._alert('無法解鎖：請先把油門拉到最低', 'error')
        else:
            attempt = object()
            with self._lock:
                if self.armed or self._arm_attempt is not None or self._state.emergency_stop:
                    return
                self._arm_attempt = attempt
            self._report(force=True)
            confirmed = False
            try:
                confirmed = link.arm()
            finally:
                with self._lock:
                    active = self._arm_attempt is attempt
                    armed = active and confirmed and self._links.link is link and not self._state.emergency_stop
                    if armed:
                        self.armed = True
                        self._armed_at = time.monotonic()
                    if active:
                        self._arm_attempt = None
            if not active:
                return
            if armed:
                self._alert('飛機已確認解鎖', 'info')
            else:
                reason = protocol.ARM_REFUSE_REASONS.get(link.status().get('arm_refused', 0))
                self._alert(f'飛機拒絕解鎖：{reason}' if reason else '解鎖未完成：未收到飛機確認', 'error')
            self._report(force=True)

    def _disarm(self, reason: str, level: str = 'warning') -> None:
        with self._lock:
            was_armed = self.armed or self._arm_attempt is not None
            self._arm_attempt = None
            self.armed = False
        ok = self._links.link.kill() if self._links.link.connected else False
        if was_armed or not ok:
            suffix = '' if ok else ' (⚠ 地面站沒有回應，請確認飛機已斷電)'
            self._alert(f'已鎖定：{reason}{suffix}', level if ok else 'error')
        self._report(force=True)

    # ── 週期性輸出 ─────────────────────────────────────────────────
    def _loop(self) -> None:
        while True:
            t0 = time.monotonic()
            try:
                self._tick(t0)
            except Exception as e:  # noqa: BLE001
                print(f'[control] {e}')
            time.sleep(max(0.0, self._period - (time.monotonic() - t0)))

    def _tick(self, now: float) -> None:
        with self._lock:
            fresh = (now - self._last_signal) <= STALE_AFTER_S
            st = self._state if fresh else protocol.ControlState.neutral()
        if not fresh and (self.armed or self._arm_attempt is not None):
            self._disarm('控制訊號中斷', level='error')
        link = self._links.link
        # 地面站自己鎖定了 (失聯保護 / 另一個控制端按了 KILL)：同步，不要繼續以為已解鎖
        if self.armed and now - self._armed_at > 1.5 and link.status().get('ground_armed') is False:
            self.armed = False
            self._alert('地面站已鎖定', 'warning')
            self._report(force=True)
        self._check_drone_health(now, link.status())
        if link.connected:
            if not self.armed:
                st = protocol.ControlState.neutral()
            if self.armed and st.speed_mode:
                center = protocol.NEUTRAL
                st = replace(st, roll=center + round((st.roll - center) * 0.5),
                             pitch=center + round((st.pitch - center) * 0.5))
            link.send_control(st, self.armed)
        self._report()

    def _check_drone_health(self, now: float, st: dict) -> None:
        """飛機回報的狀態：拒絕解鎖 / 自己鎖定、電池電壓。"""
        age = st.get('drone_rx_age_ms')
        fresh = age is not None and age < 1500
        if self.armed and fresh and now - self._armed_at > 2.0 and st.get('drone_armed') is False:
            why = protocol.ARM_REFUSE_REASONS.get(st.get('arm_refused', 0))   # 7 = 手機的開發者模式 (不是拒絕原因，不在表內)
            self._disarm(f'飛機拒絕解鎖：{why}' if why else '飛機已自行鎖定 (傾角過大或失聯保護)', level='error')
            return
        if self.armed and fresh and now - self._last_batt_alert >= 10.0:
            if st.get('battery_critical'):
                self._last_batt_alert = now
                self._alert('電池電壓嚴重不足，請立刻降落！', 'error')
            elif st.get('battery_low'):
                self._last_batt_alert = now
                self._alert('電池電量偏低，請準備降落', 'warning')

    def _report(self, force: bool = False) -> None:
        now = time.monotonic()
        if force or now - self._last_report >= 0.5 or self._last_reported_armed != self.armed:
            self._last_report = now
            self._last_reported_armed = self.armed
            self._emit('control_state', self.status())

    def _alert(self, message: str, level: str = 'info') -> None:
        print(f'[alert:{level}] {message}')
        self._emit('alert', {'level': level, 'message': message, 'ts': time.time()})

    def status(self) -> dict:
        return {'armed': self.armed, 'link': {**self._links.status(), 'arm_pending': self._arm_attempt is not None}}
