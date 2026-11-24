const phaseDurations627 = timeChangeDurations.map(seconds => seconds * 1000);
const timeCycle627 = phaseDurations627.reduce((total, duration) => total + duration, 0);

function gameTimePhase627(now = Date.now()) {
    let elapsed = now % timeCycle627;
    for (const [index, duration] of phaseDurations627.entries()) {
        if (elapsed < duration)
            return index + 1;
        elapsed -= duration;
    }
}
