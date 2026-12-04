const fireIgnitionClips = new WeakMap();

function makeFireIgnition(context) {
    const rate = context.sampleRate;
    const length = Math.round(rate * .45);
    const clip = context.createBuffer(1, length, rate);
    const samples = clip.getChannelData(0);
    let seed = 41287;
    let low = 0, mid = 0, phase = 0, peak = 0;
    for (let i = 0; i < length; ++i) {
        const t = i / rate;
        seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
        const noise = seed / 4294967296 * 2 - 1;
        low += .065 * (noise - low);
        mid += .32 * (noise - mid);
        const envelope = Math.min(1, t / .009) * (1 - Math.exp(-t / .035)) * Math.exp(-t / .098);
        const swell = .77 + .23 * Math.sin(2 * Math.PI * (27*t - 28*t*t));
        phase += 2 * Math.PI * (236 + 430 * Math.exp(-12*t)) / rate;
        const onset = (noise - mid) * .19 * Math.min(1, t/.002) * Math.exp(-t/.014);
        const tail = (noise - mid) * .10 * Math.exp(-t/.16) * Math.max(0,Math.sin(2*Math.PI*31*t));
        const body = (1.05*low + .73*(mid-low) + .19*Math.sin(phase)) * envelope * swell;
        samples[i] = Math.tanh((body + onset + tail)*1.6) * Math.min(1, (length-1-i)/(.025*rate));
        peak = Math.max(peak, Math.abs(samples[i]));
    }
    return {clip, peak};
}

function playFireIgnition(context, output, volume) {
    if (!fireIgnitionClips.has(context)) fireIgnitionClips.set(context, makeFireIgnition(context));
    const {clip, peak} = fireIgnitionClips.get(context);
    const source = context.createBufferSource();
    const gain = context.createGain();
    source.buffer = clip;
    gain.gain.value = volume * .30 * .72 / peak;
    source.connect(gain);
    gain.connect(output);
    source.start();
}
