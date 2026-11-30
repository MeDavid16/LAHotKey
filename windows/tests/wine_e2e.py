#!/usr/bin/env python3
"""End-to-end test of LAHotkey.exe under Wine + Xvfb, driven with xdotool.

Run:  DISPLAY=:77 WINEPREFIX=... python3 tests/wine_e2e.py
"""
import os, re, shutil, subprocess, sys, time

EXE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'dist', 'LAHotkey.exe')
DATA = '/tmp/hkvdata'
INI = os.path.join(DATA, 'settings.ini')
SHOTS = '/tmp/hkv-native-shots'
WINE = '/usr/lib/wine/wine64'
ENV = dict(os.environ, HKV_DATA_DIR=r'Z:\tmp\hkvdata', WINEDEBUG='-all')

passes = fails = 0
def check(cond, name, extra=''):
    global passes, fails
    if cond: passes += 1; print(f'  ✔ {name}')
    else: fails += 1; print(f'  ✘ {name} {extra}')

def sh(*a, **k): return subprocess.run(a, capture_output=True, text=True, **k).stdout.strip()
def xdo(*a): return sh('xdotool', *a)
def shot(name): sh('import', '-window', 'root', os.path.join(SHOTS, name + '.png'))

def ini():
    try: return open(INI, 'rb').read().decode('utf-16')
    except FileNotFoundError: return ''

def ini_val(section, key):
    m = re.search(r'\[' + re.escape(section) + r'\][^\[]*?^' + key + r'=(.*?)\r?$', ini(), re.M | re.S)
    return m.group(1) if m else None

def until(fn, timeout=6):
    end = time.time() + timeout
    while time.time() < end:
        v = fn()
        if v: return v
        time.sleep(0.2)
    return fn()

def find(name, timeout=8):
    end = time.time() + timeout
    while time.time() < end:
        ids = xdo('search', '--onlyvisible', '--name', name).split()
        if ids: return str(max(int(i) for i in ids))  # newest window (dialogs open after the main window)
        time.sleep(0.2)
    return None

def gone(name, timeout=8):
    end = time.time() + timeout
    while time.time() < end:
        if not xdo('search', '--onlyvisible', '--name', name): return True
        time.sleep(0.2)
    return False

def main_win():
    ids = xdo('search', '--onlyvisible', '--name', '^LAHotkey$').split()
    return str(min(int(i) for i in ids)) if ids else None  # the main window is created first

def client_origin():
    w = main_win()
    g = xdo('getwindowgeometry', w)
    x, y = map(int, re.search(r'Position: (\d+),(\d+)', g).groups())
    return x, y + 20  # below the menu bar

def press_at(x, y):
    xdo('mousemove', str(x), str(y)); time.sleep(0.25)
    xdo('mousedown', '1'); time.sleep(0.12); xdo('mouseup', '1'); time.sleep(0.5)

def click(cx, cy):
    ox, oy = client_origin()
    press_at(ox + cx, oy + cy)

def key(*keys):
    for k in keys: xdo('key', '--delay', '60', k); time.sleep(0.15)

def type_text(t):
    xdo('type', '--delay', '40', t); time.sleep(0.3)

def launch():
    p = subprocess.Popen([WINE, EXE], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    return p

def quit_app(p):
    w = main_win()
    if w:
        xdo('windowactivate', w); time.sleep(0.3)
        key('alt+f'); key('x')
    try: p.wait(8)
    except subprocess.TimeoutExpired: p.kill()
    time.sleep(1)

# Card geometry at 96 DPI (see layout()): margin 24, header 64, card 132 tall, gap 12, client width 840.
COL_W = 480  # single card, client width 520 - 2 * 20
CARD_H = 162
PICKER = (260, 116)
def select(i):
    """Shows hotkey i in the main window (Ctrl+1..6)."""
    w = main_win()
    if w: xdo('windowfocus', w); time.sleep(0.2)
    key(f'ctrl+{i + 1}'); time.sleep(0.3)
def card_xy(i):
    select(i)
    return 20, 140
def btn_setpw(i, has_pw):
    x, y = card_xy(i)
    return (x + COL_W - 16 - 70 - 4 - 60 - 4 - 48, y + 104) if has_pw else (x + COL_W - 16 - 59, y + 104)
def btn_show(i):
    x, y = card_xy(i); return x + COL_W - 16 - 70 - 4 - 30, y + 104
def btn_change_key(i):
    x, y = card_xy(i); return x + COL_W - 16 - 54, y + 66
def btn_toggle(i):
    x, y = card_xy(i); return x + COL_W - 16 - 22, y + 26
TEST_EDIT = (220, 336)
TEST_SHOW = (389, 336)
MASTER = (478, 32)
def chk_enter(i):
    x, y = card_xy(i); return x + 16 + 80 + 7, y + 126 + 12

if __name__ == '__main__':
    shutil.rmtree(DATA, ignore_errors=True); os.makedirs(DATA); os.makedirs(SHOTS, exist_ok=True)
    print(f'exe size: {os.path.getsize(EXE):,} bytes')

    print('\n# First run')
    t0 = time.time(); p = launch()
    end = time.time() + 10
    while time.time() < end and len(xdo('search', '--onlyvisible', '--name', '^LAHotkey$').split()) < 2:
        time.sleep(0.2)
    time.sleep(1.5)  # let the dialog finish positioning itself
    welcome = find('^LAHotkey$')
    check(main_win() is not None, f'main window appears ({time.time() - t0:.1f}s incl. Wine start)')
    shot('01-welcome')
    check(ini_val('Settings', 'DisclaimerAccepted') in (None, '0'), 'disclaimer not yet accepted')
    g = xdo('getwindowgeometry', welcome)
    wx, wy = map(int, re.search(r'Position: (\d+),(\d+)', g).groups())
    wh = int(re.search(r'Geometry: \d+x(\d+)', g).group(1))
    press_at(wx + 14, wy + wh - 34)   # "I understand" checkbox (bottom-left)
    shot('01c-checked')
    press_at(wx + 261, wy + wh - 31)  # Continue
    until(lambda: len(xdo('search', '--onlyvisible', '--name', '^LAHotkey$').split()) == 1, 8)
    shot('01d-continued')
    print('\n# First-time guidance')
    shot('01e-get-started')
    check(until(lambda: ini_val('Settings', 'DisclaimerAccepted') == '1'), 'disclaimer accepted and saved', repr(ini()[:80]))

    print('\n# Set password')
    click(*btn_setpw(0, False))
    d = find('Set password'); check(d is not None, 'password dialog opens')
    key('Tab')  # focus starts in the optional Username box
    type_text('S3cret+^%~(){}[]'); shot('02-password-dialog'); key('Return')
    check(gone('Set password'), 'dialog closes on Enter')
    secret = ini_val('Slot1', 'Secret') or ''
    secret = until(lambda: (ini_val('Slot1', 'Secret') or '') if len(ini_val('Slot1', 'Secret') or '') > 40 else '')
    check(len(secret) > 40, 'encrypted password saved')
    check('S3cret' not in ini(), 'password is not stored in plain text')

    print('\n# Reveal')
    click(*btn_show(0)); time.sleep(0.3); shot('03-revealed')

    print('\n# Rename')
    select(0); click(192, 166)
    check(find('Rename hotkey') is not None, 'rename dialog opens')
    key('ctrl+a'); type_text('Work email'); key('Return')
    check(gone('Rename hotkey'), 'rename dialog closes')
    check(until(lambda: ini_val('Slot1', 'Name') == '"Work email"'), 'new name saved', ini_val('Slot1', 'Name'))

    print('\n# Change hotkey')
    click(*btn_change_key(0))
    check(find('Change hotkey') is not None, 'hotkey dialog opens')
    key('ctrl+shift+k'); shot('04-hotkey-dialog'); key('Return')
    check(gone('Change hotkey'), 'hotkey dialog closes')
    check(until(lambda: ini_val('Slot1', 'Mods') == '6') and ini_val('Slot1', 'Key') == '75', 'Ctrl+Shift+K saved',
          f"{ini_val('Slot1','Mods')},{ini_val('Slot1','Key')}")

    print('\n# Duplicate and invalid hotkeys refused')
    click(*btn_change_key(1)); find('Change hotkey')
    key('ctrl+shift+k'); key('Return'); time.sleep(0.4)
    check(find('Change hotkey', 1) is not None, 'duplicate hotkey refused (dialog stays open)')
    shot('05-duplicate')
    key('BackSpace'); key('a'); key('Return'); time.sleep(0.4)
    check(find('Change hotkey', 1) is not None, 'plain letter refused')
    key('Escape'); gone('Change hotkey')
    check(until(lambda: ini_val('Slot2', 'Mods') == '4') and ini_val('Slot2', 'Key') == '123', 'slot 2 unchanged')

    print('\n# Switching hotkeys')
    select(2); time.sleep(0.3)
    check(until(lambda: ini_val('Settings', 'SelectedHotkey') == '3'), 'Ctrl+3 shows hotkey 3')
    shot('05b-hotkey3')
    click(*PICKER); time.sleep(0.8); shot('05c-picker-open')
    key('Up'); key('Up'); key('Return'); time.sleep(0.5)
    check(until(lambda: ini_val('Settings', 'SelectedHotkey') == '1'), 'the dropdown switches hotkeys')
    select(0)

    print('\n# Hotkey types the password')
    click(*TEST_EDIT)
    key('ctrl+shift+k'); time.sleep(1.5)
    click(*TEST_SHOW)  # "Show" checkbox
    shot('06-typed')

    print('\n# Settings')
    ox, oy = client_origin()
    press_at(ox + 54, oy - 10)
    check(find('Settings') is not None, 'settings dialog opens from menu bar')
    shot('07-settings')
    key('Return'); time.sleep(0.5)
    check(gone('Settings'), 'settings dialog closes with OK')

    print('\n# Press Enter: per hotkey')
    check(ini_val('Slot1', 'PressEnter') == '0' and ini_val('Slot2', 'PressEnter') == '0', 'Enter is off for every hotkey by default')
    click(*chk_enter(0)); time.sleep(0.3)
    check(until(lambda: ini_val('Slot1', 'PressEnter') == '1'), 'ticking hotkey 1 turns Enter on for it')
    check(ini_val('Slot2', 'PressEnter') == '0', 'other hotkeys are unaffected')
    click(*chk_enter(1)); time.sleep(0.3)
    check(until(lambda: ini_val('Slot2', 'PressEnter') == '1'), 'hotkey 2 can be turned on separately')
    click(*chk_enter(1)); time.sleep(0.3)
    check(until(lambda: ini_val('Slot2', 'PressEnter') == '0'), 'and off again')
    shot('07b-enter-checkbox')

    print('\n# Toggles')
    click(*btn_toggle(1)); time.sleep(0.3)
    check(until(lambda: ini_val('Slot2', 'Enabled') == '0'), 'per-hotkey toggle saved')
    click(*btn_toggle(1))
    click(*MASTER); time.sleep(0.3)
    check(until(lambda: ini_val('Settings', 'HotkeysEnabled') == '0'), 'master switch pauses all')
    shot('08-paused')
    click(*MASTER); time.sleep(0.3)
    check(until(lambda: ini_val('Settings', 'HotkeysEnabled') == '1'), 'master switch resumes')

    def nwin(): return len(xdo('search', '--onlyvisible', '--name', '^LAHotkey$').split())
    def popup_close():
        pg = xdo('getwindowgeometry', find('^LAHotkey$'))
        px, py = map(int, re.search(r'Position: (\d+),(\d+)', pg).groups())
        pw_, ph_ = map(int, re.search(r'Geometry: (\d+)x(\d+)', pg).groups())
        press_at(px + pw_ - 41, py + ph_ - 15)  # rightmost button (Close / OK)
    def pill_xy(i):
        x, y = card_xy(i); return x + COL_W - 16 - 44 - 10 - 50, y + 26
    def open_notepad():
        note = subprocess.Popen([WINE, 'notepad'], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        nw = until(lambda: find('Notepad', 0.5), 15)
        g = xdo('getwindowgeometry', nw); nx, ny = map(int, re.search(r'Position: (\d+),(\d+)', g).groups())
        xdo('windowfocus', nw); time.sleep(0.4); press_at(nx + 150, ny + 120)
        return note
    LOG = '/tmp/fake-fired.log'
    if os.path.exists(LOG): os.remove(LOG)

    print('\n# Priority mode (on by default): override another program')
    check(ini_val('Settings', 'PriorityMode') == '1', 'priority mode is on by default')
    fake = subprocess.Popen([WINE, '/tmp/fake/NVIDIA Overlay.exe'], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2.5)
    click(*btn_setpw(3, False))   # slot 4 uses Alt+F12 by default
    check(find('Set password') is not None, 'password dialog opens for slot 4')
    key('Tab'); type_text('pw4'); key('Return')
    gone('Set password'); time.sleep(1.0)
    check(nwin() == 1, 'no error pop-up: the hotkey works despite the conflict')
    shot('09b-overriding')
    note = open_notepad()
    type_text('hi ')                      # ordinary typing still passes through
    key('alt+F12'); time.sleep(2.0)
    shot('09c-override-typed')
    check(not os.path.exists(LOG), 'the other program never received Alt+F12')
    note.kill(); time.sleep(1)
    click(*pill_xy(3))
    check(until(lambda: nwin() >= 2, 6), 'clicking "Overriding \u2013 why?" explains what is overridden')
    time.sleep(1); shot('10a-override-popup')
    popup_close()
    check(until(lambda: nwin() == 1, 6), 'explanation closes')

    print('\n# Priority mode off: Key taken + explanation')
    ox, oy = client_origin()
    press_at(ox + 54, oy - 10); find('Settings')
    key('space'); key('Return'); time.sleep(0.8)   # first control is the priority checkbox
    check(until(lambda: ini_val('Settings', 'PriorityMode') == '0'), 'priority mode can be turned off')
    time.sleep(0.5); shot('11-taken-pill')
    click(*pill_xy(3))
    check(until(lambda: nwin() >= 2, 6), 'clicking "Key taken \u2013 why?" opens the explanation')
    time.sleep(1); shot('10-taken-popup')
    popup_close()
    check(until(lambda: nwin() == 1, 6), 'Close button closes the explanation')
    note = open_notepad()
    key('alt+F12'); time.sleep(1.5)
    check(os.path.exists(LOG), 'with priority off, the other program gets its hotkey back')
    note.kill(); time.sleep(1)
    fake.kill(); fake.wait(); time.sleep(1.5)
    click(*pill_xy(3))
    until(lambda: nwin() >= 2, 6); time.sleep(0.8)
    pw = find('^LAHotkey$'); xdo('windowfocus', pw); time.sleep(0.3)
    key('Tab'); key('Return')
    check(until(lambda: nwin() == 1, 8), 'Try again succeeds once the other program quits')
    press_at(ox + 54, oy - 10); find('Settings')
    key('space'); key('Return'); time.sleep(0.8)
    check(until(lambda: ini_val('Settings', 'PriorityMode') == '1'), 'priority mode back on')
    time.sleep(0.5); shot('12-after-retry')

    print('\n# Login: username, Tab, password (typed into Notepad)')
    click(*btn_setpw(0, True))
    check(find('Change login') is not None, 'login dialog opens (Change login)')
    key('shift+Tab')   # focus starts in Password when one exists; go back to Username
    type_text('bob@example.com'); key('Return')
    check(gone('Change login'), 'login saved (password kept)')
    check(until(lambda: len(ini_val('Slot1', 'User') or '') > 40), 'username stored encrypted')
    check('bob@example.com' not in ini(), 'username not stored in plain text')
    note = subprocess.Popen([WINE, 'notepad'], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    nw = until(lambda: find('Notepad', 0.5), 15)
    if nw:
        xdo('windowfocus', nw); time.sleep(0.5)
        g = xdo('getwindowgeometry', nw); nx, ny = map(int, re.search(r'Position: (\d+),(\d+)', g).groups())
        press_at(nx + 150, ny + 120)
        key('ctrl+shift+k'); time.sleep(2.0)
        shot('13-notepad-login')
        note.kill()
    check(nw is not None, 'Notepad opened for the login test')
    time.sleep(1)

    print('\n# Keyboard shortcuts')
    press_at(*[a + b for a, b in zip(client_origin(), (420, 20))])  # click the header to focus the window
    key('F1')
    check(find('How to use LAHotkey', 4) is not None, 'F1 opens How to use')
    shot('14-help'); key('Escape'); gone('How to use LAHotkey')

    print('\n# Idle CPU')
    pids = sh('pgrep', '-f', 'LAHotkey.exe').split()
    def cpu_ticks():
        t = 0
        for x in pids:
            try: f = open(f'/proc/{x}/stat').read().rsplit(')', 1)[1].split(); t += int(f[11]) + int(f[12])
            except Exception: pass
        return t
    t0 = cpu_ticks(); time.sleep(10); used = (cpu_ticks() - t0) / os.sysconf('SC_CLK_TCK')
    print(f'  CPU used while idle for 10 s: {used:.2f} s')
    check(used < 0.1, 'essentially no CPU while idle', f'{used:.2f}s')

    print('\n# Memory')
    pid = sh('pgrep', '-f', 'LAHotkey.exe').split()
    rss = sum(int(open(f'/proc/{x}/status').read().split('VmRSS:')[1].split()[0]) for x in pid if os.path.exists(f'/proc/{x}/status'))
    print(f'  RSS under Wine (includes Wine itself): {rss/1024:.1f} MB')

    print('\n# Restart keeps everything; single instance')
    quit_app(p)
    check(p.poll() is not None, 'File > Exit quits')
    p = launch(); time.sleep(2)
    check(len(xdo('search', '--onlyvisible', '--name', '^LAHotkey$').split()) == 1, 'welcome not shown again')
    check(ini_val('Settings', 'SelectedHotkey') is not None, 'last selected hotkey is remembered')
    shot('09-restarted')
    p2 = launch()
    try: p2.wait(10); single = True
    except subprocess.TimeoutExpired: single = False; p2.kill()
    check(single, 'second launch exits (single instance)')
    check(len(xdo('search', '--onlyvisible', '--name', '^LAHotkey$').split()) == 1, 'still one window')
    quit_app(p)

    print('\n# Window position is remembered')
    p = launch(); time.sleep(3); quit_app(p)
    check(until(lambda: (ini_val('Window', 'Width') or '0') != '0'), 'window size saved on exit', str(ini_val('Window', 'Width')))
    # Simulate "the user left it at 300,150 last time" and check it reopens there.
    txt = ini()
    txt = re.sub(r'(\[Window\]\r?\n)X=-?\d+\r?\nY=-?\d+', r'\1X=300\r\nY=150', txt)
    open(INI, 'wb').write(txt.encode('utf-16'))
    p = launch(); time.sleep(3)
    g = xdo('getwindowgeometry', main_win())
    x0, y0 = map(int, re.search(r'Position: (\d+),(\d+)', g).groups())
    check(abs(x0 - 300) <= 10 and abs(y0 - 150) <= 40, 'window reopens where it was left', f'{x0},{y0}')
    quit_app(p)
    # A position on a monitor that no longer exists must be ignored (window stays visible).
    txt = re.sub(r'(\[Window\]\r?\n)X=-?\d+\r?\nY=-?\d+', r'\1X=9000\r\nY=9000', ini())
    open(INI, 'wb').write(txt.encode('utf-16'))
    p = launch(); time.sleep(3)
    g = xdo('getwindowgeometry', main_win())
    x1, y1 = map(int, re.search(r'Position: (\d+),(\d+)', g).groups())
    check(x1 < 1600 and y1 < 1200, 'off-screen saved position is ignored', f'{x1},{y1}')
    quit_app(p)

    print('\n# High Contrast')
    hc_env = dict(ENV, HKV_FORCE_HIGH_CONTRAST='1')
    p = subprocess.Popen([WINE, EXE], env=hc_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(4); shot('15-high-contrast')
    check(main_win() is not None, 'app runs with High Contrast colors')
    quit_app(p)

    print(f'\n{passes} passed, {fails} failed')
    sys.exit(1 if fails else 0)
