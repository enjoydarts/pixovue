import os
from pathlib import Path
import socket
import subprocess
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[3] / 'linux/packaging/scripts/seat0-autostart.sh'
UNITS = 'pixovue-display.target pixovue-ui.service pixovue-alert.service'
START = '--user --no-block start ' + UNITS

class SeatAutostartTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='pv-seat-')
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.runtime = root / 'runtime'
        self.runtime.mkdir()
        self.config = root / 'etc-pixovue'
        self.config.mkdir()
        (self.config/'pixovue.conf').write_text(f'PIXOVUE_ALLOWED_CLIENT_UID={os.getuid()}\n')
        self.script = root / 'seat0-autostart.sh'
        self.script.write_text(SOURCE.read_text().replace('/etc/pixovue', str(self.config))
                               .replace('/tmp/.X11-unix', str(self.runtime)))
        self.calls = root / 'calls'
        (root/'loginctl').write_text("""#!/bin/sh
case "$1" in
  show-seat)
    [ "$2 $3 $4 $5" = "seat0 -p ActiveSession --value" ] || exit 1
    echo 3 ;;
  show-session)
    case "$2" in 3|4) ;; *) exit 1 ;; esac
    if [ "$2" = 4 ] && [ "$4" = Remote ]; then echo yes; else printenv "SESSION_$4"; fi ;;
  *) exit 2 ;;
esac
""")
        (root/'systemctl').write_text("""#!/bin/sh
if [ "$2" = show-environment ]; then
    echo "WAYLAND_DISPLAY=$MANAGER_WAYLAND"
    exit 0
fi
printf '%s\\n' "$*" >> "$CALLS"
""")
        (root/'sleep').write_text("""#!/bin/sh
if [ -n "$LOGIN_DELAY" ]; then mv "$XDG_RUNTIME_DIR/wayland-0" "$XDG_RUNTIME_DIR/wayland-1"; fi
""")
        for name in ('loginctl','systemctl','sleep'):
            (root/name).chmod(0o755)
        self.env = dict(PATH=f'{root}:/usr/bin:/bin', XDG_RUNTIME_DIR=str(self.runtime),
                        XDG_SESSION_ID='3', WAYLAND_DISPLAY='wayland-0', CALLS=str(self.calls),
                        SESSION_Seat='seat0', SESSION_Remote='no', SESSION_Class='user',
                        SESSION_Type='wayland', SESSION_Active='yes', SESSION_User=str(os.getuid()))
        sock = socket.socket(socket.AF_UNIX)
        self.addCleanup(sock.close)
        sock.bind(str(self.runtime/'wayland-0'))
        sock.listen(1)

    def invoke(self, *args, ok=True, **env):
        self.calls.unlink(missing_ok=True)
        result = subprocess.run(['/bin/sh', str(self.script), *args], env=self.env | env,
                                text=True, capture_output=True)
        self.assertEqual(result.returncode==0, ok, result.stderr)
        calls = self.calls.read_text().splitlines() if self.calls.exists() else []
        if not ok:
            self.assertEqual(calls, [])
        return calls

    def test_direct_login(self):
        self.assertEqual(self.invoke(), ['--user import-environment XDG_SESSION_TYPE WAYLAND_DISPLAY', START])
        self.assertEqual((self.runtime/'pixovue-seat').read_text(), '3\n')

    def test_systemd_autostart_without_logind_id(self):
        del self.env['XDG_SESSION_ID']
        self.assertIn(START, self.invoke())
        self.assertEqual((self.runtime/'pixovue-seat').read_text(), '3\n')

    def test_wait_for_manager_display_and_socket(self):
        self.assertIn(START, self.invoke(WAYLAND_DISPLAY='', MANAGER_WAYLAND='wayland-0'))
        self.assertIn(START, self.invoke(WAYLAND_DISPLAY='wayland-1', LOGIN_DELAY='yes'))

    def test_x11_requires_local_display_socket(self):
        sock = socket.socket(socket.AF_UNIX)
        self.addCleanup(sock.close)
        sock.bind(str(self.runtime/'X7'))
        sock.listen(1)
        for display in (':7', ':7.0'):
            self.assertIn(START, self.invoke(SESSION_Type='x11', DISPLAY=display))
        for display in ('localhost:7', ':7.invalid', ':77'):
            self.invoke(SESSION_Type='x11', DISPLAY=display, ok=False)

    def test_unavailable_seat_and_remote_sessions(self):
        for case in [dict(XDG_SESSION_ID='4'), dict(SESSION_Seat='seat1'),dict(SESSION_Active='no'),
                     dict(SESSION_Class='greeter'), dict(SESSION_Type='tty'), dict(SESSION_User='wrong'),
                     dict(XDG_SESSION_ID='',SSH_CONNECTION='test'), dict(SSH_TTY='test'), dict(XDG_SESSION_ID='invalid/session'),
                     dict(XDG_SESSION_ID='',WAYLAND_DISPLAY='wayland-99'),dict(WAYLAND_DISPLAY='')]:
            with self.subTest(case=case):
                self.invoke(ok=False, **case)

    def test_local_and_system_maintenance(self):
        for path in [self.runtime/'pixovue-maintenance', self.config/'maintenance']:
            path.touch()
            self.invoke(ok=False)
            path.unlink()

    def test_unenrolled(self):
        (self.config/'pixovue.conf').write_text('PIXOVUE_ALLOWED_CLIENT_UID=\n')
        self.invoke(ok=False)

    def test_service_condition_only_validates_enrolled_session(self):
        self.invoke('check', ok=False)
        self.invoke('resume', ok=False)
        self.invoke()
        self.assertEqual(self.invoke('check'), [])
        self.assertEqual(self.invoke('resume'), ['--user start ' + UNITS])
        self.invoke('check', ok=False, SESSION_Active='no')
        self.invoke('check', ok=False, SESSION_Remote='yes')

if __name__ == '__main__':
    unittest.main()
