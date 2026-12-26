"""Windows x64 taskbar smoke tests. Default only checks a private desktop.
Requires Python 3.10+ and pywin32. Pass --run to test a disposable copy
of the isolated app/ build alongside this script. Test fixtures require a
portable configuration, disabled update checks, GDI transparency enabled,
WeatherPro with empty test credentials, and hardware initialization compiled out.
No desktop switching, pointer/keyboard injection, or contact with the live shell.
"""
from __future__ import annotations
import argparse
import configparser
import ctypes as C
from ctypes import wintypes as W
import json
import os
from pathlib import Path
import tempfile
import shutil
import time
import uuid

BASE = Path(__file__).resolve().parent
TEMPLATE = BASE / "app"
APP = TEMPLATE
EXE = APP / "TrafficMonitor.exe"
HOST_CLASS = "TrafficMonitor_TaskbarSmoke"
DESKTOP = "TM_Test_" + uuid.uuid4().hex
LOG = []
u = C.WinDLL("user32", use_last_error=True)
k = C.WinDLL("kernel32", use_last_error=True)


def api(lib,name,res,*args):
    fn = getattr(lib,name)
    fn.restype, fn.argtypes = res, list(args)
    return fn
CreateDesktop = api(u,"CreateDesktopW",W.HANDLE,W.LPCWSTR,W.LPCWSTR,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p)
ThreadDesktop = api(u,"GetThreadDesktop",W.HANDLE,W.DWORD)
SetDesktop = api(u,"SetThreadDesktop",W.BOOL,W.HANDLE)
CloseDesktop = api(u,"CloseDesktop",W.BOOL,W.HANDLE)
CurrentThread = api(k,"GetCurrentThreadId",W.DWORD)
UiName = api(u,"GetUserObjectInformationW",W.BOOL,W.HANDLE,C.c_int,C.c_void_p,W.DWORD,C.POINTER(W.DWORD))
Timeout = api(u,"SendMessageTimeoutW",C.c_ssize_t,W.HWND,W.UINT,W.WPARAM,W.LPARAM,W.UINT,W.UINT,C.POINTER(C.c_size_t))


def require(ok,msg):
    if not ok: raise RuntimeError(msg)


def record(event,**values):
    entry=dict(event=event,**values)
    LOG.append(entry)
    print(json.dumps(entry,ensure_ascii=True),flush=True)


def desktop_name(handle):
    buf=C.create_unicode_buffer(128)
    n=W.DWORD()
    require(UiName(handle,2,buf,C.sizeof(buf),C.byref(n)),"Cannot inspect desktop")
    return buf.value

original = ThreadDesktop(CurrentThread())
# DESKTOP_READOBJECTS, CREATEWINDOW, CREATEMENU, ENUMERATE and WRITEOBJECTS.
private = CreateDesktop(DESKTOP,None,None,0,0xC7,None)
require(private and SetDesktop(private),f"Private desktop unavailable ({C.get_last_error()})")
require(desktop_name(ThreadDesktop(CurrentThread()))==DESKTOP,"Unexpected desktop")
import win32api as a
import win32con as c
import win32gui as g
import win32process as p
import win32event as ev
import win32job as jobs
import pywintypes

SHELL_CLASS = "Shell_TrayWnd"
BRIDGE = "Windows.UI.Composition.DesktopWindowContentBridge"
TRAY_SIGNAL = c.WM_USER+1005
TASKBAR_CREATED = g.RegisterWindowMessage("TaskbarCreated")
EXIT=0xE141
OPTIONS, OPTIONS2 = 32829, 32831
controls = {"transparent":1108,"portable":1094,"tray":1142,"cpu":1130,"plugins":1140}
shell = 0
shell_events = []
test_pid = 0
job = None
current = None
app_top = 0
hidden_samples = 0


def pump():
    g.PumpWaitingMessages()


def pid(hwnd):
    if not hwnd: return 0
    try: return p.GetWindowThreadProcessId(hwnd)[1]
    except pywintypes.error: return 0


def checked(hwnd):
    require(test_pid and pid(hwnd)==test_pid,"Unexpected test window owner")
    root = g.GetAncestor(hwnd,2)
    require(root in own_windows() or (shell and root==shell), "Window outside private desktop")
    return hwnd


def send(hwnd,msg,w=0,l=0):
    out=C.c_size_t()
    if not Timeout(checked(hwnd),msg,w,l,2,1200,C.byref(out)):
        raise RuntimeError(f"Message timeout {msg:#x}, error {C.get_last_error()}")
    return out.value


def post(hwnd,msg,w=0,l=0):
    g.PostMessage(checked(hwnd),msg,w,l)


def cls(hwnd):
    try: return g.GetClassName(hwnd)
    except pywintypes.error: return ""


def own_windows(parent=0):
    found=[]
    def collect(h,_):
        if pid(h)==test_pid: found.append(h)
        return True
    if parent:
        if g.IsWindow(parent): g.EnumChildWindows(parent,collect,None)
    else:
        g.EnumDesktopWindows(private,collect,None)
    return found


def snapshot():
    # Report only class names and counts, never desktop text, plugin settings or paths.
    return [{"class":cls(h),"visible":bool(g.IsWindowVisible(h)),"children":len(own_windows(h))} for h in own_windows()]


def wait(find,label,seconds=8):
    global hidden_samples
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        pump()
        if current and ev.WaitForSingleObject(current,0)==0:
            raise RuntimeError(f"Early exit during {label}, code {p.GetExitCodeProcess(current):#x}")
        if app_top and g.IsWindow(app_top):
            require(not g.IsWindowVisible(app_top),"Host unexpectedly became visible")
            hidden_samples+=1
        result=find()
        if result: return result
        time.sleep(.025)
    raise RuntimeError(f"Timeout: {label}. Test windows: {snapshot()}")


def settle(duration):
    when=time.monotonic()+duration
    wait(lambda:time.monotonic()>=when,"settle",duration+2)

def shell_proc(hwnd,msg,w,l):
    if msg == c.WM_COPYDATA:
        # Accept shell notifications sent to this test window. Do not decode opaque packets.
        shell_events.append((int(hwnd),pid(w)))
        return 1
    return g.DefWindowProc(hwnd,msg,w,l)


def register_classes():
    for name in (SHELL_CLASS,BRIDGE,"Start","TrayNotifyWnd"):
        wc=g.WNDCLASS()
        wc.hInstance=a.GetModuleHandle(None)
        wc.lpszClassName=name
        wc.lpfnWndProc=shell_proc
        g.RegisterClass(wc)


def make_shell():
    global shell
    require(not shell and not g.FindWindow(SHELL_CLASS,None),"Unexpected existing shell on private desktop")
    x,y=a.GetSystemMetrics(0),a.GetSystemMetrics(1)
    def window(name,parent,x,y,width,height):
        style=c.WS_VISIBLE|(c.WS_CHILD if parent else c.WS_POPUP)
        return g.CreateWindowEx(c.WS_EX_NOACTIVATE,name,"TM private test",style,x,y,width,height,parent,0,a.GetModuleHandle(None),None)
    shell=window(SHELL_CLASS,0,0,y-48,x,48)
    window(BRIDGE,shell,0,0,x,48)
    window("Start",shell,x//2-150,0,48,48)
    window("TrayNotifyWnd",shell,x-175,0,175,48)
    require(g.FindWindow(SHELL_CLASS,None)==shell and pid(shell)==os.getpid() and bool(g.FindWindowEx(shell,0,BRIDGE,None)), "Unexpected desktop shell")
    pump()


def drop_shell():
    global shell
    require(current is None,"Do not remove substitute during a test run")
    if shell:
        require(pid(shell)==os.getpid(),"Unexpected shell process")
        g.DestroyWindow(shell)
        shell=0
    require(not g.FindWindow(SHELL_CLASS,None),"Private desktop did not detach")


def read_ini(path):
    require(path.is_file() and path.resolve().is_relative_to(APP),"Missing test config " + path.name)
    raw=path.read_bytes()
    codec="utf-16" if raw[:2] in (b"\xff\xfe",b"\xfe\xff") else "utf-8-sig"
    ini=configparser.ConfigParser(interpolation=None,strict=False)
    ini.read_string(raw.decode(codec))
    return ini


def preflight(missing=False):
    require(EXE.is_file() and EXE.resolve()==EXE and APP.parent==BASE,"Private binary not present")
    data=EXE.read_bytes()
    for forbidden in ("TrafficMonitor-1419J3XLKL1w8OZc","TrafficMonitor-e8Ahk24HP6JC8hDy","TrafficMonitor_r7XZaS4p"):
        require(forbidden.encode("utf-16le") not in data,"Production marker found")
    require(HOST_CLASS.encode("utf-16le") in data,"Test class marker not present")
    require(b"asInvoker" in data and b"requireAdministrator" not in data,"Test executable must use asInvoker")
    with tempfile.TemporaryFile(dir=APP): pass
    require("TrafficMonitor-SmokeTest".encode("utf-16le") in data,"Missing test mutex")
    require("\\TrafficMonitor\\".encode("utf-16le") not in data, "Actual AppData location not allowed")
    if missing:
        require(APP!=TEMPLATE and not (APP/"global_cfg.ini").exists(),"Missing-global test needs a fresh clone")
    else:
        require(read_ini(APP/"global_cfg.ini").getboolean("config","portable_mode"),"Expected portable mode")
    ini=read_ini(APP/"config.ini")
    require(not ini.getboolean("general","check_update_when_start"),"Disable startup updates in the test configuration")
    require(ini.getint("general","hardware_monitor_item",fallback=0) in (0,1),"Unexpected hardware configuration for smoke fixture")
    require(ini.getboolean("config","show_notify_icon",fallback=True),"Tray icon must be enabled")
    require(read_ini(APP/"plugins"/"WeatherPro.ini").get("weatherpro","api_type")=="api_qweather","Use the offline test plugin configuration")
    for path in APP.rglob("*"):
        require(not path.is_symlink() and path.resolve().is_relative_to(APP),"Linked test files are not supported")
    require(not g.FindWindow(HOST_CLASS,None),"Test class already exists on the private desktop")


def check_resources():
    handle=a.LoadLibraryEx(str(EXE),0,0x22)  # As data / image resources only, no entry point.
    try:
        dialogs=set(a.EnumResourceNames(handle,5))
        require({102,337}.issubset(dialogs) and not dialogs.intersection({138,149,163,341}),"Unexpected dialog resources")
        sizes=[]
        for resource,expected in [(130,10),(137,13)]:
            menu=g.LoadMenu(handle,resource)
            try:
                level=g.GetSubMenu(menu,0)
                count=g.GetMenuItemCount(level)
                require(count==expected and g.GetSubMenu(level,0) and g.GetSubMenu(level,8 if resource==130 else 11),"Bad compiled menu")
                require(g.GetMenuItemID(level,count-1)==EXIT,"Missing compiled Exit command")
                sizes.append(count)
            finally:
                g.DestroyMenu(menu)
        record("compiled_resources",dialogs=len(dialogs),menu_sizes=sizes)
    finally:
        a.FreeLibrary(handle)

def launch(missing=False):
    global current,app_top,test_pid,job
    preflight(missing)
    check_resources()
    shell_events.clear()
    job=jobs.CreateJobObject(None,DESKTOP+"_job")
    limits=jobs.QueryInformationJobObject(job,jobs.JobObjectExtendedLimitInformation)
    limits["BasicLimitInformation"]["LimitFlags"] |= jobs.JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    jobs.SetInformationJobObject(job,jobs.JobObjectExtendedLimitInformation,limits)
    si=p.STARTUPINFO()
    si.lpDesktop="WinSta0\\"+DESKTOP
    # Start suspended to assign the process to a cleanup job before any app code runs.
    current,thread,test_pid,tid=p.CreateProcess(str(EXE),f'"{EXE}"',None,None,False,c.CREATE_SUSPENDED,None,str(APP),si)
    try:
        jobs.AssignProcessToJobObject(job,current)
        p.ResumeThread(thread)
    finally:
        thread.Close()
    app_top=wait(lambda: g.FindWindow(HOST_CLASS,None),"hidden host",8)
    checked(app_top)
    require(not g.IsWindowVisible(app_top),"Visible main window")
    record("hidden_host",private=True,shell=bool(shell))


def child_taskbar():
    if not shell: return 0
    return next((h for h in own_windows(shell) if cls(h)=="#32770" and g.IsWindowVisible(h) and g.GetAncestor(h,1)==shell),0)


def require_taskbar():
    h=wait(child_taskbar,"embedded taskbar",12)
    checked(h)
    r=g.GetWindowRect(h)
    require(r[2]>r[0] and r[3]>r[1],"Empty taskbar window")
    record("embedded_taskbar",width=r[2]-r[0],height=r[3]-r[1],shell_packets=len(shell_events))
    return h


def options():
    for h in own_windows():
        if cls(h)=="#32770" and g.IsWindowVisible(h):
            for child in own_windows(h):
                if cls(child)=="SysTabControl32" and g.GetDlgCtrlID(child)==1035: return h,child
    return None


def colors():
    ini=read_ini(APP/"config.ini")
    return ini.getint("task_bar","task_bar_back_color"), ini.getint("task_bar","transparent_color")

def toggle_transparency(dlg,box):
    before=colors()
    require(before[0]==before[1] and g.IsWindowEnabled(box),"Starting transparency not enabled")
    old=child_taskbar()
    post(box,c.BM_CLICK)
    wait(lambda:send(box,c.BM_GETCHECK)==0,"uncheck transparency")
    post(g.GetDlgItem(dlg,1147),c.BM_CLICK)
    wait(lambda:child_taskbar() and child_taskbar()!=old and not g.IsWindowEnabled(app_top) and colors()[0]!=colors()[1],"apply opaque")
    require(g.IsWindow(dlg) and send(box,c.BM_GETCHECK)==0,"Apply unexpectedly closed settings")
    off=colors()
    old=child_taskbar()
    post(box,c.BM_CLICK)
    wait(lambda:send(box,c.BM_GETCHECK)==1,"recheck transparency")
    post(g.GetDlgItem(dlg,c.IDOK),c.BM_CLICK)
    wait(lambda:not g.IsWindow(dlg) and child_taskbar() and child_taskbar()!=old and colors()[0]==colors()[1],"confirm transparency")
    after=colors()
    require(after==before,"Background changed during transparency toggle")
    record("transparent_apply_ok",before=before,after_apply=off,after_ok=after)

def check_options(source,toggle=False):
    dlg,tab=wait(options,"settings dialog from "+source,12)
    require(send(tab,0x1304)==2,"Expected exactly two settings tabs")
    require(send(tab,0x130B)==0,"Taskbar tab not selected by default")
    settle(.4)
    children=own_windows(tab)
    # ID 1108 is reused by a radio button on the hidden General page.
    ui={name:next((h for h in children if g.GetDlgCtrlID(h)==id and bool(g.IsWindowVisible(g.GetParent(h)))==(name=='transparent')),0) for name,id in controls.items()}
    require(all(ui.values()),"Missing taskbar or general settings controls: "+str([k for k,v in ui.items() if not v]))
    require(g.IsWindowVisible(ui["transparent"]) and not g.IsWindowVisible(ui["tray"]),"Unexpected page visibility")
    states={i:send(ui[i],c.BM_GETCHECK) for i in ("transparent","portable","tray","cpu")}
    require(states["transparent"] and states["portable"] and states["tray"] and states["cpu"],"Unexpected options state "+str(states))
    require(bool(g.IsWindowEnabled(ui["tray"]))==bool(shell),"Incorrect forced-tray fallback")
    post(tab,0x1330,1,0)  # TCM_SETCURFOCUS
    wait(lambda:send(tab,0x130B)==1 and g.IsWindowVisible(ui["tray"]),"switch to general settings",3)
    post(tab,0x1330,0,0)
    wait(lambda:send(tab,0x130B)==0 and g.IsWindowVisible(ui["transparent"]),"switch to taskbar settings",3)
    if toggle:
        toggle_transparency(dlg,ui["transparent"])
    else:
        post(dlg,c.WM_COMMAND,c.IDCANCEL)
        wait(lambda:not g.IsWindow(dlg),"dismiss settings")
    record("settings",source=source,tabs=2,switched=True,controls=states)
    return states


def check_dialog(bar,command,control,kind,name,query):
    post(bar,c.WM_COMMAND,command)
    def query_dialog():
        for dlg in own_windows():
            if cls(dlg)=="#32770" and g.IsWindowVisible(dlg):
                for h in own_windows(dlg):
                    if g.GetDlgCtrlID(h)==control and cls(h)==kind: return dlg,h
    dlg,element=wait(query_dialog,name,10)
    count=send(element,query)
    require(0<count<10000,"Unexpected item count for "+name)
    post(dlg,c.WM_COMMAND,c.IDCANCEL)
    wait(lambda:not g.IsWindow(dlg),"dismiss "+name)
    record(name,items=count)

def check_menu(owner,tray):
    if tray: post(owner,TRAY_SIGNAL,0,c.WM_RBUTTONUP)
    else: post(owner,c.WM_RBUTTONUP,0,0)
    menu_window=wait(lambda:next((h for h in own_windows() if cls(h)=="#32768" and g.IsWindowVisible(h)),0),"tray menu" if tray else "taskbar menu",4)
    menu=send(menu_window,0x01E1) # MN_GETHMENU on the menu window
    count=g.GetMenuItemCount(menu)
    ids=[g.GetMenuItemID(menu,i) for i in range(count)]
    expected=10 if tray else 13
    require(count==expected and g.GetSubMenu(menu,0) and g.GetSubMenu(menu,8 if tray else 11),"Incorrect menu structure")
    require({32772,32826,32886,OPTIONS if tray else OPTIONS2,EXIT}.issubset(ids),"Missing command")
    if not tray: require(33405 in ids and 33403 in ids,"Missing display settings or Task Manager")
    post(owner,c.WM_CANCELMODE)
    wait(lambda:not g.IsWindowVisible(menu_window),"dismiss menu",4)
    record("tray_menu" if tray else "taskbar_menu",items=count,network_entries=g.GetMenuItemCount(g.GetSubMenu(menu,0)))


def terminate_test():
    global current,test_pid,app_top,job
    if current:
        if ev.WaitForSingleObject(current,0)!=0:
            if app_top and pid(app_top)==test_pid:
                post(app_top,c.WM_CLOSE)
            until=time.monotonic()+3
            while ev.WaitForSingleObject(current,0)!=0 and time.monotonic()<until:
                pump()
                time.sleep(.03)
            if ev.WaitForSingleObject(current,0)!=0:
                p.TerminateProcess(current,42)
                ev.WaitForSingleObject(current,2000)
                record("test_cleanup_forced")
        current.Close()
        current=None
    if job:
        job.Close()
        job=None
    test_pid=0
    app_top=0


def check_exit(owner):
    settle(.35)
    post(owner,c.WM_COMMAND,EXIT)
    deadline=time.monotonic()+10
    while ev.WaitForSingleObject(current,0)!=0:
        pump()
        if time.monotonic()>=deadline: raise RuntimeError("Test process failed to exit normally: "+str(snapshot()))
        time.sleep(.03)
    code=p.GetExitCodeProcess(current)
    require(code==0,f"Unexpected test exit {code:#x}")
    require(not g.IsWindow(app_top) and not child_taskbar(),"Window remains after exit")
    require(not list(APP.glob("*.dmp")),"Test process created an exception dump")
    record("clean_exit",source="tray" if owner==app_top else "taskbar",code=code,shell_packets=len(shell_events))
    terminate_test()


def check_taskbar_icons():
    """Compare the actual saved items and theme slots with the taskbar icon preset."""
    cfg = read_ini(APP / "config.ini")
    tb = cfg["task_bar"]
    styles = cfg["taskbar_default_style"]
    source = configparser.ConfigParser(interpolation=None)
    local = APP / "taskbar-icons.ini"
    path = local if local.exists() else BASE.parent / "presets" / "taskbar-icons.ini"
    source.read(path, encoding="utf-8-sig")
    bar = source["task_bar"]
    # One active plug-in in this fixture. DIMM follows it in the color table.
    slots = dict(up=0, down=1, cpu=2, memory=3, cpu_temp=5, memory_temp=14)
    rows = [[name.strip() for name in source["layout"][key].split(",")] for key in ("top", "bottom")]
    names = [role for pair in zip(*rows) for role in pair]
    require(len(names) == len(slots) and set(names) == set(slots), "Invalid preset rows")
    require(tb.getboolean("cpu_ram_layout_applied"), "Layout was not saved")
    require(tb.getint("tbar_display_item") == 8239, "Unexpected enabled items")
    require(tb["plugin_display_item"].strip(",") == "QvgpuGO5", "Weather not preserved")
    require(tb["item_order"].split(",")[:6] == [str(slots[n]) for n in names], "Wrong item order")
    require(not tb.getboolean("horizontal_arrange"), "Expected a two-row layout")
    for key in ("item_space", "value_right_align", "separate_value_unit_with_space"):
        require(tb[key] == bar[key], "Setting mismatch: " + key)
    icons = tb["font_name"] == bar["font_name"]
    require(icons or tb["font_name"] == "Arial", "Unexpected font")
    require(tb.getint("font_size") == (bar.getint("font_size") if icons else 12), "Unexpected font size")
    fallback = ("▲", "▼", "CPU", "RAM", "CPU", "RAM")
    for role, plain in zip(slots, fallback):
        key = role + "_string"
        expected = bar[key].strip('"') if icons else plain + " "
        require(tb[key].strip('"') == expected, "Wrong label: " + role)
    for theme, slot in (("dark", 1), ("light", 4)):
        prefix = f"default{slot}_"
        require(tb.getint(theme + "_default_style") == slot - 1, "Wrong theme slot")
        require(styles.getboolean(prefix + "specify_each_item_color"), "Per-item colors disabled")
        colors = list(map(int, styles[prefix + "text_color"].strip(",").split(",")))
        require(len(colors) == 30, "Expected 14 native items and one plug-in")
        def color(role):
            text = source[theme][role]
            require(len(text) == 7 and text.startswith("#"), "Expected #RRGGBB")
            return int.from_bytes(bytes.fromhex(text[1:]), "little")
        for role, i in slots.items():
            require(colors[2*i:2*i+2] == [color(role), color("value")], f"Wrong {theme} color for {role}")
        require(styles[prefix + "back_color"] == styles[prefix + "transparent_color"], "Transparency lost")
    record("taskbar_icons", font=tb["font_name"], labels=6, dark=1, light=4, external=local.exists())


def exercise():
    launch()
    bar=require_taskbar()
    settle(1.1)
    check_taskbar_icons()
    check_menu(app_top,True)
    check_menu(bar,False)
    check_dialog(bar,33405,1017,"ListBox","display_items",0x018B)
    check_dialog(bar,32826,1035,"SysTabControl32","traffic_history",0x1304)
    check_dialog(bar,32772,1017,"SysListView32","network_info",0x1004)
    check_dialog(bar,32886,1017,"SysListView32","plugin_manager",0x1004)
    modules={Path(p.GetModuleFileNameEx(current,module)).name.lower() for module in p.EnumProcessModules(current)}
    loaded=any("weatherpro" in m for m in modules)
    record("plugin_loaded",weatherpro=loaded)
    require(loaded,"Expected isolated WeatherPro plugin")
    post(bar,c.WM_COMMAND,OPTIONS2)
    states=check_options("taskbar",toggle=True)
    bar=require_taskbar()
    post(bar,c.WM_CLOSE)
    settle(.35)
    require(g.IsWindow(bar) and child_taskbar()==bar,"A standalone WM_CLOSE removed the taskbar")
    record("standalone_close_ignored",embedded=True)
    n=len(shell_events)
    post(app_top,TASKBAR_CREATED)
    wait(lambda:child_taskbar() and child_taskbar()!=bar,"recreate taskbar after TaskbarCreated")
    bar=require_taskbar()
    require(len(shell_events)>n,"No notification traffic after TaskbarCreated")
    record("taskbar_created",new_shell_packets=len(shell_events)-n)
    post(app_top,TRAY_SIGNAL,0,c.WM_LBUTTONDBLCLK)
    require(check_options("tray callback")==states,"State changed after taskbar recreation")
    check_exit(bar)
    drop_shell()
    require(APP!=TEMPLATE and APP.resolve().parent==BASE and APP.name.startswith("case-"),"Not a temporary clone")
    (APP/"global_cfg.ini").unlink()
    use_decoy="test_roaming\\".encode("utf-16le") in EXE.read_bytes()
    if use_decoy:
        decoy=APP/"test_roaming"/"config.ini"
        decoy.parent.mkdir(exist_ok=True)
        decoy_contents=b"[general]\r\ncheck_update_when_start = false\r\nhardware_monitor_item = 0\r\n[config]\r\nshow_notify_icon = true\r\n[task_bar]\r\ntask_bar_back_color = 2170912\r\ntransparent_color = 2694196\r\n"
        decoy.write_bytes(decoy_contents)
    launch(missing=True)
    settle(2.2)
    require(not g.FindWindow(SHELL_CLASS,None),"Unexpected shell on fallback run")
    visible=[cls(h) for h in own_windows() if g.IsWindowVisible(h) and cls(h) not in ("tooltips_class32","UAC_InputIndicatorOverlayWnd","UAC Input Indicator")]
    require(not visible,"Visible window without shell: "+str(visible))
    post(app_top,c.WM_COMMAND,OPTIONS)
    require(check_options("no shell")==states,"State changed after restart")
    record("no_shell_fallback",hidden=True)
    make_shell()
    post(app_top,TASKBAR_CREATED)
    require_taskbar()
    settle(.7)
    check_menu(app_top,True)
    check_exit(app_top)
    require(read_ini(APP/"global_cfg.ini").getboolean("config","portable_mode"),"Portable setting lost")
    if use_decoy:
        require(decoy.read_bytes()==decoy_contents and list(decoy.parent.iterdir())==[decoy],"Roaming decoy changed")
    record("portable_recovered",global_missing_at_launch=True,roaming_conflict_tested=use_decoy)
    for name in ("history_traffic.dat","history_traffic.dat.bak"):
        require((APP/name).is_file() and (APP/name).stat().st_size>0,"Expected portable traffic history "+name)
    check_taskbar_icons()
    record("portable_history",saved=True,backup=True)
    require(colors()[0]==colors()[1],"Transparency setting not preserved")

def check_local_preset():
    """Exercise a modified file in a clean, disposable installation."""
    shutil.copyfile(TEMPLATE / "config.ini", APP / "config.ini")
    custom = configparser.ConfigParser(interpolation=None)
    custom.read(BASE.parent / "presets" / "taskbar-icons.ini", encoding="utf-8-sig")
    custom["layout"]["top"] = "cpu, up, cpu_temp"
    custom["layout"]["bottom"] = "memory, down, memory_temp"
    custom["task_bar"]["font_size"] = "10"
    custom["task_bar"]["item_space"] = "9"
    custom["task_bar"]["up_string"] = '"↑ "'
    custom["dark"]["memory_temp"] = "#8ACDEF"
    custom["light"]["cpu"] = "#763524"
    path = APP / "taskbar-icons.ini"
    with path.open("w", encoding="utf-8-sig") as stream:
        custom.write(stream)
    launch()
    require_taskbar()
    check_taskbar_icons()
    check_exit(app_top)
    saved = read_ini(APP / "config.ini")["task_bar"]
    path.write_bytes((BASE.parent / "presets" / "taskbar-icons.ini").read_bytes())
    launch()
    require_taskbar()
    after = read_ini(APP / "config.ini")["task_bar"]
    for key in ("up_string", "item_space", "font_size", "item_order", "task_bar_text_color"):
        require(after[key] == saved[key], "Saved choice was overwritten on restart: " + key)
    check_exit(app_top)
    record("saved_icons_preserved", result=True)


def isolated_run():
    global APP,EXE
    preflight()
    originals={p:p.read_bytes() for p in TEMPLATE.rglob("*.ini")}
    with tempfile.TemporaryDirectory(dir=BASE,prefix="case-") as root:
        APP=Path(root)
        EXE=APP/"TrafficMonitor.exe"
        shutil.copytree(TEMPLATE,APP,dirs_exist_ok=True,ignore=shutil.ignore_patterns("*.dmp","*.log","history_traffic.dat*","test_roaming"))
        try:
            exercise()
            check_local_preset()
        finally:
            terminate_test()
    require(all(p.read_bytes()==data for p,data in originals.items()),"Template changed during test")
    record("complete",hidden_samples=hidden_samples,template_configs_unchanged=True)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--run",action="store_true")
    args=parser.parse_args()
    try:
        register_classes()
        make_shell()
        record("private_desktop_ready",private=True,shell_substitute=True)
        if args.run:
            isolated_run()
        else:
            g.EnumDesktopWindows(private,lambda hwnd,_:True,None)
            record("self_check",launched=False)
    except BaseException as error:
        record("failure",detail=str(error).replace(str(BASE),"<test>").replace(str(Path.home()),"<user>"))
        raise
    finally:
        terminate_test()
        if shell: drop_shell()
        for name in (SHELL_CLASS,BRIDGE,"Start","TrayNotifyWnd"):
            try: g.UnregisterClass(name,a.GetModuleHandle(None))
            except pywintypes.error: pass
        SetDesktop(original)
        CloseDesktop(private)
        (BASE/("runtime.json" if args.run else "desktop.json")).write_text(json.dumps(LOG,ensure_ascii=False,indent=2),encoding="utf-8")
