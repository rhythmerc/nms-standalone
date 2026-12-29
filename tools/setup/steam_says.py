"""Asks the player's own Steam on this computer, running and signed in, what the game itself asks it: does the account have the game, is it the full
game or the free trial, and which of its DLC. Prints `has <app>` for each yes. Nothing about the account is read, printed or sent.
Leaves with 1 if the account does not have the game, 2 if Steam gave no answer. For a moment Steam may show the game as being played.
(The calls are by place in the tables of Steamworks' public headers: SteamClient020, STEAMAPPS_INTERFACE_VERSION008.)"""
import ctypes, os, sys
APP = 275850
ASKED = (2790030, 2789850)  # the full game: the first if the game was started as 275850, else the second (NMS.exe, 0x142C92020)
os.environ['SteamAppId'] = os.environ['SteamGameId'] = str(APP)
yes, whole, at, text = ctypes.c_bool, ctypes.c_int, ctypes.c_void_p, ctypes.c_char_p

def fail(why): print(why, file=sys.stderr); sys.exit(2)
def call(what, place, gives, *args):  # args: (type, value)
    table = ctypes.cast(what, ctypes.POINTER(ctypes.POINTER(at)))[0]
    return ctypes.CFUNCTYPE(gives, at, *(t for t, _ in args))(table[place])(what, *(v for _, v in args))

path = next((p for p in (os.path.expanduser(q) for q in ('~/.steam/sdk64/steamclient.so', '~/.local/share/Steam/linux64/steamclient.so')) if os.path.exists(p)), None)
if not path: fail('Steam is not installed here')
steam = ctypes.CDLL(path)
steam.CreateInterface.restype, steam.CreateInterface.argtypes = at, [text, at]
client = steam.CreateInterface(b'SteamClient020', None)
if not client: fail('this Steam does not know the interface')
pipe = call(client, 0, whole)
if not pipe: fail('Steam is not running')
user = call(client, 2, whole, (whole, pipe))
if not user: call(client, 1, yes, (whole, pipe)); fail('nobody is signed in to Steam')
status = 2
apps = call(client, 15, at, (whole, user), (whole, pipe), (text, b'STEAMAPPS_INTERFACE_VERSION008'))
if apps:
    if not call(apps, 0, yes) or call(apps, 9, yes): status = 1  # (or it has it for a free weekend)
    else:
        status = 0
        for one in ASKED:
            if call(apps, 6, yes, (ctypes.c_uint32, one)): print('has', one)
        for i in range(call(apps, 10, whole)):
            one, there, name = ctypes.c_uint32(), yes(), ctypes.create_string_buffer(256)
            if call(apps, 11, yes, (whole, i), (at, ctypes.addressof(one)), (at, ctypes.addressof(there)), (at, ctypes.addressof(name)), (whole, 256)) and call(apps, 7, yes, (ctypes.c_uint32, one.value)): print('has', one.value)
call(client, 4, None, (whole, pipe), (whole, user))
call(client, 1, yes, (whole, pipe))
sys.stdout.flush()
os._exit(status)  # (Steam's library has threads of its own)
