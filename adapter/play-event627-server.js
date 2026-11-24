// The recovered 627 payload for both event packets is one unsigned DWORD.
const playEventRequest = 0x3b6606bc;
const playEventReply = 0x3b7606bd;
const playEventHistory = 0x27b5056d;
const helpKeyEvent = 1;
const scalarPacketStamp = 0x39e806b0;
const scalarPacketTable = va(0x008d5160);
const clientSocketTable = va(0x008ea9a4);
const eventVisits = new Map();
let visitSequence = 0;
let databaseSequence = 0;

function playEventCharacter(connection) {
    if (!connection.readPointer().equals(clientSocketTable) ||
        connection.add(connectionVersion).readU32() !== 627 || connection.add(4012).readU8() !== 0)
        return null;
    const account = connection.add(0xa60).readU32();
    const networkId = connection.add(0xa6c).readU32();
    const character = connection.add(0xaa4).readU32();
    return (networkId !== 0 && character !== 0 && playEventAccounts.has(account))
        ? {account, character} : null;
}

function requestPlayEventData(point, visit, eventId) {
    const request = ++databaseSequence;
    let result;
    const reply = recv("play-event-db-" + request, message => { result = message.payload; });
    send({point, request, account_id:visit.account, character_id:visit.character,
        visit_id:visit.token, event_id:eventId});
    reply.wait();
    return result;
}

function sendPlayEventPacket(connection, stamp, body) {
    const response = newScalarPacket();
    if (response.isNull()) {
        send({point:"play_event_allocation_failed"});
        return;
    }
    response.add(4).writeU32(1);
    response.add(16).writeU32(stamp);
    response.add(20).writeU32(body);
    enqueuePacket(connection, response);
}

Interceptor.attach(va(0x00440e30), {
    onEnter() {
        const output = outputConnections.get(this.threadId);
        if (!output || output.version !== 627 ||
            !this.context.ecx.readPointer().equals(va(0x008d699c)))
            return;
        const identity = playEventCharacter(output.connection);
        if (!identity)
            return;
        const connectionKey = output.connection.toString();
        const prior = eventVisits.get(connectionKey);
        if (!prior || prior.character !== identity.character || prior.account !== identity.account) {
            const token = playEventVisitPrefix + (++visitSequence).toString(16).padStart(12, "0");
            eventVisits.set(connectionKey, {...identity, token});
        }
    },
});

Interceptor.attach(va(0x00551930), {
    onEnter() {
        eventVisits.delete(this.context.ecx.toString());
    },
});

function sendPlayEventHistory(connection, visit) {
    visit.historySent = true;
    try {
        const count = requestPlayEventData("load_play_event_history", visit, helpKeyEvent);
        if (Number.isSafeInteger(count) && count >= 0 && count <= 0xffffffff)
            sendPlayEventPacket(connection, playEventHistory, count);
    } catch (error) {
        send({point:"play_event_history_error", message:String(error)});
    }
}

Interceptor.attach(va(0x004024d0), {
    onEnter(args) {
        const input = inputConnections.get(this.threadId);
        if (!input || input.version !== 627)
            return;
        const visit = eventVisits.get(input.connection.toString());
        const identity = visit && playEventCharacter(input.connection);
        if (!identity || identity.character !== visit.character || identity.account !== visit.account)
            return;
        const stream = args[0].add(16).readPointer();
        const start = stream.add(4).readPointer();
        const end = stream.add(8).readPointer();
        if (end.sub(start).toInt32() !== 8 || start.readU32() !== playEventRequest ||
            start.add(4).readU32() !== helpKeyEvent)
            return;
        this.input = input;
        input.readingPlayEvent = true;
    },
    onLeave() {
        if (this.input)
            this.input.readingPlayEvent = false;
    },
});

// This class supplies an owned native allocation and the existing scalar reader.
// The decoded object's dispatch opcode still comes from the actual frame.
Interceptor.attach(va(0x00739560), {
    onEnter(args) {
        if (this.returnAddress.equals(va(0x004024fb)) && args[0].toUInt32() === playEventRequest &&
            inputConnections.get(this.threadId)?.readingPlayEvent)
            args[0] = ptr(scalarPacketStamp);
    },
});

const packetHandlerAddress = va(0x00552830);
const ordinaryPacketHandler = new NativeFunction(packetHandlerAddress, "int", ["pointer", "pointer"], native);
const newScalarPacket = new NativeFunction(va(0x00407190), "pointer", []);
const enqueuePacket = new NativeFunction(va(0x007625a0), "void", ["pointer", "pointer"], native);
const releasePacket = new NativeFunction(va(0x00401ce0), "int", ["pointer"], native);

Interceptor.replace(packetHandlerAddress, new NativeCallback((connection, packet) => {
    const visit = eventVisits.get(connection.toString());
    const identity = visit && playEventCharacter(connection);
    const eligible = identity && identity.account === visit.account && identity.character === visit.character;

    // Emit history from the authenticated application worker once a field visit exists.
    // This also keeps the transmission out of the transport serializer's own callbacks.
    if (eligible && !visit.historySent)
        sendPlayEventHistory(connection, visit);

    if (packet.isNull() || !packet.readPointer().equals(scalarPacketTable) ||
        packet.add(16).readU32() !== playEventRequest)
        return ordinaryPacketHandler(connection, packet);
    const eventId = packet.add(20).readU32();
    if (!eligible || eventId !== helpKeyEvent)
        return ordinaryPacketHandler(connection, packet);

    try {
        if (requestPlayEventData("record_play_event", visit, eventId) === true)
            sendPlayEventPacket(connection, playEventReply, eventId);
    } catch (error) {
        send({point:"play_event_handler_error", message:String(error)});
    }
    return releasePacket(packet);
}, "int", ["pointer", "pointer"], "thiscall"));

send({state:"play_event_compat_ready"});
