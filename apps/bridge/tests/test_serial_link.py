import threading
import time

import link
import protocol


class FakeSer:
    def __init__(self):
        self.written = []

    def write(self, data):
        self.written.append(bytes(data))


def make():
    texts = []
    sl = link.SerialLink(texts.append, 'COM_FAKE')
    sl._ser = FakeSer()
    sl._port_open = True
    return sl, texts


def test_not_connected_until_status():
    sl, _ = make()
    assert not sl.connected
    sl._handle_line('STATUS,0,-1,-1,0,0,0')
    assert sl.connected
    assert sl.status()['ground_armed'] is False


def test_geo_lines_forwarded_status_not():
    sl, texts = make()
    sl._handle_line('GEO,wsqqqxy1k,10,1,1,7.4,8')
    sl._handle_line('STATUS,0,100,1,1,2,7.4')
    assert texts == ['GEO,wsqqqxy1k,10,1,1,7.4,8']


def test_usb_heartbeat_waits_for_valid_status(monkeypatch):
    sl, _ = make()
    serial = sl._ser
    lines = iter([b'STATUS,invalid\n', b'STATUS,0,-1,-1,0,0,0\n'])

    def readline():
        line = next(lines, None)
        if line is None:
            sl._stop.set()
            return b''
        assert not serial.written
        return line

    monkeypatch.setattr(sl._stop, 'wait', lambda timeout: None)
    monkeypatch.setattr(link, 'serial', type('SerialModule', (), {'Serial': lambda *a, **k: serial}))
    serial.readline = readline
    serial.reset_input_buffer = lambda: None
    serial.close = lambda: None
    sl._run()
    assert serial.written == [protocol.frame(protocol.FRAME_USB_HEARTBEAT)]


def test_serial_reports_confirmed_radio_mode():
    sl, texts = make()
    sl._handle_line('STATUS,0,-1,-1,0,0,0')
    sl._handle_line('RADIO,checking')
    assert '正在切換' in sl.status()['detail']
    sl._handle_line('RADIO,lr')
    assert 'LR 已啟用' in sl.status()['detail']
    sl._handle_line('RADIO,normal')
    assert '一般 ESP-NOW' in sl.status()['detail']
    assert texts == []


def test_arm_confirmed_by_status():
    sl, _ = make()
    sl._handle_line('STATUS,0,-1,-1,0,0,0')
    threading.Timer(0.1, lambda: sl._handle_line('STATUS,1,50,1,0,0,7.4')).start()
    assert sl.arm() is True
    frame = sl._ser.written[0]
    assert frame[2] == protocol.FRAME_CONTROL
    assert sl.status()['drone_armed'] is True


def test_arm_times_out_without_status():
    sl, _ = make()
    sl._handle_line('STATUS,0,-1,-1,0,0,0')
    sl.STATUS_TIMEOUT_S = 10
    t = time.monotonic()
    assert sl.arm() is False
    assert time.monotonic() - t < 3


def test_arm_waits_for_drone_confirmation():
    sl, _ = make()
    sl._handle_line('STATUS,0,20,0,0,0,7.4')
    def report():
        sl._handle_line('STATUS,1,20,0,0,0,7.4,0,100,1')
        assert sl.status()['arm_pending']
        time.sleep(0.06)
        sl._handle_line('STATUS,1,20,1,0,0,7.4,0,100,0')

    worker = threading.Timer(0.03, report)
    worker.start()
    assert sl.arm()
    assert sl.status()['drone_armed']
    assert not sl.status()['arm_pending']
    worker.join()


def test_kill_sends_three_frames():
    sl, _ = make()
    assert sl.kill()
    assert len(sl._ser.written) == 3


def test_request_pid_collects_five_axes():
    sl, _ = make()

    def feed():
        for a in ('roll', 'pitch', 'yaw', 'rate_roll', 'rate_pitch'):
            sl._handle_line(f'PID,{a},1,2,3')
    threading.Timer(0.1, feed).start()
    out = sl.request_pid(timeout=2)
    assert len(out) == 5 and out['roll'] == {'p': 1.0, 'i': 2.0, 'd': 3.0}


def test_status_flags_and_wifi_shares_line_handling():
    texts = []
    w = link.WifiLink(texts.append, '127.0.0.1')
    w.connected = True
    w._handle_line('STATUS,1,120,1,0.5,-0.5,7.40,6')
    w._handle_line('GEO,wsqqqxy1k,10,1,1,7.4,8')
    st = w.status()
    assert st['drone_armed'] is True and st['mpu_calibrated'] is True and st['drone_calibrating'] is True
    assert texts == ['GEO,wsqqqxy1k,10,1,1,7.4,8']


def test_status_without_drone_has_no_calibration_info():
    sl, _ = make()
    sl._handle_line('STATUS,0,-1,-1,0,0,0,7')
    st = sl.status()
    assert st['drone_rx_age_ms'] is None and st['mpu_calibrated'] is None and st['drone_calibrating'] is False
