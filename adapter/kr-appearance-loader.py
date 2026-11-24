"""Enable the existing native equipment loader for KR appearance definitions."""

from hashlib import sha256
from functools import lru_cache
import json
from contextlib import closing
from importlib import import_module
from pathlib import Path
import subprocess
import sys
import _winapi


RUN = Path(__file__).resolve().parent
PROCESS_TERMINATE = 0x0001
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
BUILDS = {
    "GameServer.exe": (
        "GameServer/GameServer.exe",
        "b92aadda01e59039ea66f0120c71350c9e916ad988883cfb02be40b7de3431ce",
        0x4D5C10,
        (0x4D3E40, 0x6B5F50, 0x4D5B24),
    ),
    "AuctionAgent.exe": (
        "Agent/Auction/AuctionAgent.exe",
        "bf9794b283b449e908eb6f6152cbdb1fe222d82a90da0e901a2ca350d00f2e1a",
        0x4726A0,
        (0x4708D0, 0x41F580, 0x4725B4),
    ),
}

PATCH = """
rpc.exports.enable = function(tableAddress) {
    const image = Process.mainModule;
    const table = image.base.add(tableAddress - 0x400000);
    const first = table.add(125);
    if (table.add(124).readU8() !== 5 || first.readU8() !== 7 || first.add(1).readU8() !== 7)
        throw new Error('Unexpected equipment dispatch table');
    // The switch key is the original type minus one. Type 125 is equipment.
    Memory.patchCode(first, 2, code => code.writeByteArray([5, 5]));
    return [first.readU8(), first.add(1).readU8()];
};

let appearanceSlotType;
rpc.exports.enableslots = function() {
    const base = Process.mainModule.base;
    const legacy = base.add(0x8de240 - 0x400000);
    const lookup = base.add(0x47f990 - 0x400000);
    if (legacy.add(41 * 2).readU16() !== 125 || legacy.add(42 * 2).readUtf16String(5) !== 'saver')
        throw new Error('Unexpected legacy equipment slot table');
    appearanceSlotType = new NativeCallback(cell => {
        if (cell === 42)
            return 126;
        if (cell === 43)
            return 127;
        return cell < 42 ? legacy.add(cell * 2).readU16() : 0;
    }, 'uint16', ['uint8']);
    Interceptor.replace(lookup, appearanceSlotType);
    Interceptor.flush();
    const readType = new NativeFunction(lookup, 'uint16', ['uint8']);
    return [41, 42, 43, 44].map(cell => readType(cell));
};

rpc.exports.enableranges = function(loaderAddress, insertAddress, loaderReturnAddress, rows) {
    const base = Process.mainModule.base;
    const address = va => base.add(va - 0x400000);
    const loaderReturn = address(loaderReturnAddress);
    const ranges = new Map(rows.map(([item, type, limits]) => [item, {type, limits}]));
    Interceptor.attach(address(loaderAddress), {
        onEnter() {
            const applied = new Map();
            this.applied = applied;
            this.registration = Interceptor.attach(address(insertAddress), {
                onEnter(args) {
                    if (!this.returnAddress.equals(loaderReturn))
                        return;
                    const pair = args[1];
                    const item = pair.readU32();
                    const restored = ranges.get(item);
                    if (!restored)
                        return;
                    const definition = pair.add(4).readPointer();
                    if (definition.isNull() || definition.add(12).readU32() !== item ||
                            definition.add(22).readU16() !== restored.type)
                        return;
                    for (const [index, level] of restored.limits.entries())
                        definition.add(44 + 2 * index).writeS16(level);
                    applied.set(item, restored.limits.map((_, index) => definition.add(44 + 2 * index).readS16()));
                }
            });
            Interceptor.flush();
        },
        onLeave(result) {
            this.registration.detach();
            send({state:"item_level_ranges_loaded", loader_succeeded:(result.toUInt32() & 0xff) === 1,
                  ranges:Array.from(this.applied.entries()), missing:rows.map(row => row[0]).filter(item => !this.applied.has(item))});
        }
    });
    Interceptor.flush();
};
"""


def catalog_needs_appearance_slots():
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if sql.execute("SELECT OBJECT_ID('dbo.RC627_StockPurchasable', 'V')").fetchval() is None:
            return False
        return sql.execute("""
            SELECT TOP (1) 1
              FROM dbo.RC627_StockPurchasable AS P
              JOIN dbo.RC627_StockStageItem AS S ON S.StockID=P.StockID
              JOIN dbo.RC_GetItemList AS I ON I.id=S.ItemID
             WHERE I.type IN (126,127);
        """).fetchval() == 1


@lru_cache(maxsize=1)
def binding_item_ranges():
    catalog = import_module("install-kr-bind-catalog")
    items = import_module("install-kr-shop-items")
    _, cache = items.archived_definitions()
    rows = []
    for item in sorted(catalog.recipe_item_ids(catalog.binding_recipes())):
        definition = cache["objects"][cache["item_index"][item]]
        record = definition["record"]
        if definition["class"] != "ItemDefEquip" and record["short_values"] != (0, -1, 0, -1):
            rows.append((item, record["values"][1], record["short_values"]))
    return rows


class SpawnedServer:
    """Wait for a server process created in Frida's suspended state."""

    def __init__(self, pid):
        self.pid = pid
        self.returncode = None
        self.instrumentation = None
        access = _winapi.SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE
        self.handle = _winapi.OpenProcess(access, False, pid)

    def poll(self):
        if self.returncode is None and _winapi.WaitForSingleObject(self.handle, 0) == _winapi.WAIT_OBJECT_0:
            self.returncode = _winapi.GetExitCodeProcess(self.handle)
        return self.returncode

    def terminate(self):
        if self.poll() is None:
            _winapi.TerminateProcess(self.handle, 1)

    def wait(self, timeout=None):
        if self.returncode is not None:
            self.close()
            return self.returncode
        delay = _winapi.INFINITE if timeout is None else int(timeout * 1000)
        if _winapi.WaitForSingleObject(self.handle, delay) == _winapi.WAIT_TIMEOUT:
            raise subprocess.TimeoutExpired("GameServer or AuctionAgent", timeout)
        self.returncode = _winapi.GetExitCodeProcess(self.handle)
        self.close()
        return self.returncode

    def close(self):
        if self.instrumentation is not None:
            session, _ = self.instrumentation
            if not session.is_detached:
                session.detach()
            self.instrumentation = None
        if self.handle is not None:
            _winapi.CloseHandle(self.handle)
            self.handle = None


def launch(path, logs, *, appearance_slots=False):
    expected, digest, table, range_hooks = BUILDS[path.name]
    if path.resolve() != (RUN / "server" / expected).resolve() or sha256(path.read_bytes()).hexdigest() != digest:
        raise RuntimeError("Unexpected local appearance-loader target")
    sys.path.insert(0, str(RUN.parent.parent / "TOOLS/frida-env/Lib/site-packages"))
    import frida

    device = frida.get_local_device()
    pid = device.spawn([str(path)], cwd=str(path.parent))
    process = None
    try:
        process = SpawnedServer(pid)
        session = device.attach(pid)
        try:
            script = session.create_script(PATCH)
            ranges = binding_item_ranges()
            range_log = logs / f"{path.stem}-item-level-ranges.json"

            def record_ranges(message, _):
                data = message.get("payload", {})
                if data.get("state") == "item_level_ranges_loaded":
                    range_log.write_text(json.dumps({"pid": pid, **data}, indent=2) + "\n", encoding="utf-8")

            script.on("message", record_ranges)
            script.load()
            values = script.exports_sync.enable(table)
            if values != [5, 5]:
                raise RuntimeError("Appearance dispatch table did not retain the equipment branches")
            expected_slots = []
            if appearance_slots and path.name == "GameServer.exe":
                expected_slots = script.exports_sync.enableslots()
                if expected_slots != [125, 126, 127, 0]:
                    raise RuntimeError("The equipment lookup returned unexpected types")
            if ranges:
                script.exports_sync.enableranges(*range_hooks, ranges)
            if expected_slots or ranges:
                process.instrumentation = (session, script)
        finally:
            if process.instrumentation is None:
                session.detach()
        (logs / f"{path.stem}-appearance-loader.json").write_text(json.dumps({
            "process": pid, "image_sha256": digest, "table_va": hex(table),
            "types_loaded_as_equipment": [126, 127],
            "slot_types_41_to_44": expected_slots,
        }) + "\n", encoding="utf-8")
        device.resume(pid)
        return process
    except BaseException:
        try:
            device.kill(pid)
        except frida.ProcessNotFoundError:
            pass
        if process is not None:
            process.close()
        raise
