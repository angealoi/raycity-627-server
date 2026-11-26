"use strict";

// 580 RaceAgent.exe -> 627 KR client wire conversion (RaceAgent sends these packets to the client
// over its own TCP connection, so the GameServer adapter cannot reach them).
// Spec: specs-20261124/sweep-race-traffic-auction.md sections 3 and 4.1. Every address below was
// re-read in the RaceAgent.exe IDA database and checked against the 627 reader (see per-entry notes).
//
// Three hooks change the packet body; one hook only tells them which connection is being serialized:
//   RA1  0x004CBBC0  result record writer     + u16 *(record+40) at the end of every record
//                    (PcRaceVictoryInfo, PcRaceResult, PcRaceResult_Match); 627 reader 0x0046EDED
//   RA2  0x00510B50  match member conditional struct writer: u32 0 x4 BEFORE it, i.e. right after
//                    the member's third string (PcMatchInfo, PcMatchGroupResult,
//                    PcMatchGroupResult_Tournament, PcRaceResult_Match); 627 reader 0x00493A7C
//   RA3  0x00428C50  PqNotifyMatchFee writer  + u8 0 at the end; 627 reader 0x004D6F7E
//   SER  0x006954F0  per-connection serialization loop (thiscall, ecx = TCP connection). The packet
//                    write vtable slot is only called from inside it (via 0x004295C0 at 0x00695663),
//                    so the connection of the current thread tells whether the bytes go to a client.
//
// Server-to-server paths are not converted: RaceAgent -> Center traffic is serialized by the same
// loop on the Center connection, which is *(global 0x007ED4D0 + 8) (the object 0x00414FD0 passes to
// 0x006953F0). When the current connection is that one, or no serialization frame is active, the
// body is left untouched.
//
// No client version is available in RaceAgent (PqLoginAgent carries no version), so every client
// connection is treated as 627. The launcher declares `const allClients627`; when it is false the
// hooks stay installed but nothing is converted.
//
// All addresses are 580 RaceAgent.exe addresses (image base 0x00400000).

const raceBase = Process.getModuleByName("RaceAgent.exe").base;
const raceVa = n => raceBase.add(n - 0x400000);
const raceThiscall = { abi: "thiscall", exceptions: "propagate" };
const convertAllClients627 = typeof allClients627 === "undefined" ? true : Boolean(allClients627);

const RACE_ADDR = {
    serializeLoop: 0x006954F0,   // connection serialization loop, thiscall(ecx=connection), plain ret
    centerLink: 0x007ED4D0,      // Center link object; +8 holds its TCP connection (see 0x00414FD0)
    resultRecord: 0x004CBBC0,    // cdecl(archive, record) -> archive; 0x004CCCF0 calls it per record
    memberCondition: 0x00510B50, // cdecl(archive, struct) -> archive; only caller 0x00510CB0 (+0x510D4D)
    matchFee: 0x00428C50         // thiscall(ecx=packet, archive), retn 4; vtable 0x00791568 slot 2
};
const CENTER_LINK_CONNECTION_OFFSET = 8;
const ARCHIVE_WRITER_OFFSET = 16;                      // archive+16 -> stream object
const WRITE_U8 = 28, WRITE_U16 = 32, WRITE_U32 = 36;   // stream vtable slots (0x1C/0x20/0x24 in the IDA code)
const RECORD_VALUE_OFFSET = 40;                        // result record u16 that 627 reads last
const RECORD_ID_OFFSET = 4, RECORD_RANK_OFFSET = 16;   // only for the log line

// First bytes of each hooked function in the original RaceAgent.exe. A different build must not be hooked.
const EXPECTED_PROLOGUE = [
    [RACE_ADDR.serializeLoop, "55 8b ec 81 ec dc 00 00 00 89 8d 24 ff ff ff c7"],
    [RACE_ADDR.resultRecord, "55 8b ec 83 ec 40 8b 45 0c 8a 08 88 4d ff"],
    [RACE_ADDR.memberCondition, "55 8b ec 83 ec 0c 8b 45 0c 8a 08 88 4d ff"],
    [RACE_ADDR.matchFee, "55 8b ec 83 ec 20 89 4d e0 8b 45 08 50 8b 4d e0"]
];

function verifyRacePrologues() {
    for (const [address, expected] of EXPECTED_PROLOGUE) {
        const want = expected.split(" ");
        const got = Array.from(new Uint8Array(raceVa(address).readByteArray(want.length)),
            b => b.toString(16).padStart(2, "0"));
        if (got.join(" ") !== want.join(" ")) {
            send({ point: "race627_install_error", address: "0x" + address.toString(16),
                   expected: want.join(" "), actual: got.join(" ") });
            throw new Error("Unexpected RaceAgent.exe bytes at 0x" + address.toString(16));
        }
    }
}

const raceSlots = new Map();
function raceSlot(writer, offset) {
    const target = writer.readPointer().add(offset).readPointer();
    const key = target.toString();
    let fn = raceSlots.get(key);
    if (!fn) {
        fn = new NativeFunction(target, "void", ["pointer", "uint32"], raceThiscall);
        raceSlots.set(key, fn);
    }
    return fn;
}
const racePutU8 = (w, v) => raceSlot(w, WRITE_U8)(w, v);
const racePutU16 = (w, v) => raceSlot(w, WRITE_U16)(w, v);
const racePutU32 = (w, v) => raceSlot(w, WRITE_U32)(w, v);
const raceWriterOf = archive => {
    const writer = archive.add(ARCHIVE_WRITER_OFFSET).readPointer();
    if (writer.isNull())
        throw new Error("archive has no stream writer");
    return writer;
};

// threadId -> TCP connection being serialized by the innermost active 0x006954F0 frame.
const serializing = new Map();
const raceCounters = { adapted: {}, skipped: {} };

function count(table, key) {
    table[key] = (table[key] || 0) + 1;
    return table[key];
}

// Returns the client connection of the current thread, or null (and logs why) when the packet must stay 580.
function clientConnectionOrNull(point) {
    let reason = null;
    const connection = serializing.get(Process.getCurrentThreadId());
    if (!convertAllClients627)
        reason = "all_clients_off";
    else if (connection === undefined)
        reason = "no_serialize_frame";
    else if (connection.equals(raceVa(RACE_ADDR.centerLink).add(CENTER_LINK_CONNECTION_OFFSET).readPointer()))
        reason = "center_link";
    if (reason === null)
        return connection;
    const n = count(raceCounters.skipped, point + ":" + reason);
    if (n <= 3 || n % 100 === 0)
        send({ point: "race627_skipped", target: point, reason, times: n });
    return null;
}

function guardedRace(point, body) {
    try {
        return body();
    } catch (err) {
        send({ point: point + "_error", reason: String(err) });
        throw err;
    }
}

function installRace627() {
    verifyRacePrologues();

    // SER: remember which connection the current thread is serializing for.
    Interceptor.attach(raceVa(RACE_ADDR.serializeLoop), {
        onEnter() {
            this.previous = serializing.get(this.threadId);
            serializing.set(this.threadId, this.context.ecx);
        },
        onLeave() {
            if (this.previous !== undefined)
                serializing.set(this.threadId, this.previous);
            else
                serializing.delete(this.threadId);
        }
    });

    // RA1: 627 reads one more u16 (record+40) after the u32 at record+64. Append it once the original
    // record writer has finished; the value is the 580 record's own u16 (rank or team rank, inferred).
    Interceptor.attach(raceVa(RACE_ADDR.resultRecord), {
        onEnter(args) {
            if (clientConnectionOrNull("result_record") === null)
                return;
            this.archive = args[0];
            this.record = args[1];
        },
        onLeave() {
            if (this.archive === undefined)
                return;
            guardedRace("race_record627", () => {
                const value = this.record.add(RECORD_VALUE_OFFSET).readU16();
                racePutU16(raceWriterOf(this.archive), value);
                count(raceCounters.adapted, "result_record");
                send({ point: "race_record627_adapted", character: this.record.add(RECORD_ID_OFFSET).readU32(),
                       rank: this.record.add(RECORD_RANK_OFFSET).readU16(), appended_u16: value,
                       total: raceCounters.adapted.result_record });
            });
        }
    });

    // RA2: 627 reads u32 x4 after the member's third string and before the conditional struct. The
    // original helper writes that struct first thing, so writing before it puts the zeros in place.
    Interceptor.attach(raceVa(RACE_ADDR.memberCondition), {
        onEnter(args) {
            if (clientConnectionOrNull("match_member") === null)
                return;
            guardedRace("match_member627", () => {
                const writer = raceWriterOf(args[0]);
                for (let i = 0; i < 4; i++)
                    racePutU32(writer, 0);   // meaning unknown (627 members +12..+24)
                count(raceCounters.adapted, "match_member");
                send({ point: "match_member627_adapted", inserted_u32: 4,
                       total: raceCounters.adapted.match_member });
            });
        }
    });

    // RA3: 627 PqNotifyMatchFee ends with one more u8 (this+60) after the u32 at this+56.
    Interceptor.attach(raceVa(RACE_ADDR.matchFee), {
        onEnter(args) {
            if (clientConnectionOrNull("match_fee") === null)
                return;
            this.archive = args[0];
        },
        onLeave() {
            if (this.archive === undefined)
                return;
            guardedRace("match_fee627", () => {
                racePutU8(raceWriterOf(this.archive), 0);   // meaning unknown
                count(raceCounters.adapted, "match_fee");
                send({ point: "match_fee627_adapted", appended_u8: 0, total: raceCounters.adapted.match_fee });
            });
        }
    });
}

// The launcher calls dispose() before unloading: remove every listener so that no server thread is inside
// one of this script's callbacks when it is freed.
rpc.exports.dispose = function () {
    Interceptor.detachAll();
    Interceptor.flush();
    serializing.clear();
    return true;
};
rpc.exports.stats = function () {
    return { adapted: raceCounters.adapted, skipped: raceCounters.skipped };
};

installRace627();
send({ state: "race627_agent_ready", all_clients: convertAllClients627,
       hooks: ["serialize_loop", "result_record", "match_member", "match_fee"] });
