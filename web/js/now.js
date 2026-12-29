/* The big card that says how the wearer is, and the page Now below it. */
(function () {
  const { $, esc, put, say, at, time, list, watch: W, phone } = PP;
  PP.pages = {};

  /* ---------- the big card ---------- */
  const CANT = "Can't measure right now", KEEP = "Keep the finger still for a few seconds.", TROUBLE = {
    no_finger: ["Not measuring", "No finger on the sensor."],
    measuring: ["Measuring", KEEP], moving: [CANT, "The hand is moving. " + KEEP],
    weak_signal: [CANT, "The pulse is faint. Rest the finger lightly on the sensor."], no_sensor: [CANT, "The finger sensor does not answer. Check its cable."],
  };
  const ago = s => s < 60 ? "just now" : PP.lasts(s) + " ago";
  const call = n => { const p = ((W.settings || {}).phone || "").replace(/[^\d+]/g, ""); return p ? `<a class="btn line" href="tel:${p}">Call ${esc(n)}</a>` : ""; };

  /* tone is the colour of the card: ok, watch, cant, none, alert. urgent: show the card on every page */
  PP.answer = d => {
    const n = d.name || "Mum", a = d.alert, l = d.last || {}, falls = d.motion ? " The watch still notices falls." : "";
    if (d.reason === "lost" && a) return { tone: "alert", urgent: "lost", say: "Lost the watch", why: `The last news was an alert: ${PP.headline(a.kind, n)}${at(a.t)}. Please check on ${n} now.`, act: call(n) };
    if (d.reason === "lost") return { tone: "none", urgent: "lost", say: d.heard ? "Lost the watch" : "Can't find the watch", why: (d.heard ? `Nothing heard since ${time(d.heard)}, so this page can't tell how ${n} is.` : "") + " Is this phone on the right WiFi, and the watch switched on?" };
    if (d.state === "ALERT") {
      const x = a || { kind: "", t: d.since, id: 1 }, value = PP.reading(x.kind, x), when = `${at(x.t)}, ${ago(d.now - x.t)}.`;
      return { tone: "alert", urgent: x.id, alarm: true, say: x.kind === "sos" && x.by ? x.by + " needs help" : PP.headline(x.kind, n),
        why: (x.kind === "sos" ? x.by ? "Asked for help on a phone" : "Help was asked for" : x.kind === "fall" ? "The watch noticed a fall" : value || PP.thing(x.kind)) + when, sent: sent(d, x), act: who(d, x, n) };
    }
    if (d.ask > 0 || a && !a.told) {
      const k = a ? a.kind : d.reason, value = PP.reading(k, d);
      return { tone: "watch", urgent: a ? a.id : 1, ask: d.ask || 0, say: k === "fall" ? `Did ${n} fall?` : `Is ${n} OK?`,
        why: `${value ? value + ". " : ""}The watch vibrates and shows "Are you OK?". Without an answer it tells the family.` };
    }
    const next = d.state === "OK" ? "Heart rate and oxygen are normal now." : PP.reading(d.reason, d);
    if (l.how === "answered") return { tone: "watch", say: `${l.who || "Someone"} is on the way since ${time(l.end)}`, why: `${PP.thing(l.kind)}${at(l.t)}. ${next}`, act: call(n) };
    if (l.how === "wearer") return { tone: "watch", say: `${n} answered "I'm OK"`, why: `${PP.thing(l.kind)}${at(l.t)}, answered${at(l.end)}. Please call ${n} all the same. ${next}`, act: call(n) };
    if (d.state === "OK") return { tone: "ok", say: n + " is OK", why: l.how === "recovered" ? `${PP.thing(l.kind)}${at(l.t)}. Normal again since ${time(l.end)}.` : "Heart rate and oxygen are normal." + (d.motion ? " No fall noticed." : "") };
    if (d.state === "POSSIBLE_CONCERN") return { tone: "watch", say: PP.headline(d.reason, n), why: `${PP.reading(d.reason, d) || PP.thing(d.reason)}. If this lasts half a minute, the watch asks ${n}.` };
    if (d.state === "UNKNOWN" && !d.reason) return { tone: "none", say: "Looking for the watch", why: "This takes a few seconds." };
    // The usual case: the watch is worn, the finger sensor is not. That is no trouble, so it does not sound like one
    if (d.rest) return { tone: "cant", say: "The watch is resting", why: `Nothing has moved since ${time(d.rest)}. Maybe nobody is wearing it.${falls}` };
    if (d.reason === "no_finger" && d.motion) return { tone: "cant", say: "Watching for falls", why: "Pulse and oxygen need a finger on the sensor." };
    const t = TROUBLE[d.reason === "ok" ? "measuring" : d.reason] || [CANT, "The signal is not clear. " + KEEP];
    return { tone: d.state === "UNKNOWN" ? "none" : "cant", say: t[0], why: `${t[1]} ${d.reason === "measuring" ? "" : "This is not an alarm."}${falls}` };
  };

  /* Only says that a message left when the watch says so */
  const sent = (d, a) => d.demo ? "Demo: no phone is rung." : a.sent ? `Message sent to the family${at(a.sent)}.` : d.net === 3 && !d.full && d.now - a.told < 10 ? "Sending the message to the family."
    : `No message has left the watch${d.net !== 3 ? ": it has no internet" : d.full ? ": today's free messages are used up" : " yet"}. Only phones with this page open show the alert.`;

  let going = {};                                                // the tap on "is going" that waits for the watch
  function who(d, a, n) {
    const all = ((W.settings || {}).people || []).map(p => p.name), names = [...all.filter(x => x === phone.me), ...all.filter(x => x !== phone.me)], mine = going.id === a.id ? going : {};
    return `<p class="ask">Who is going?</p>${(names.length ? names : [phone.me || "Family"]).map((x, i) => `<button class="btn${i ? " line" : ""}" data-go="${esc(x)}"${mine.busy ? " disabled" : ""}>${mine.busy === x ? "Telling the watch..." : esc(x) + " is going"}</button>`).join("")}
      <p role="alert">${esc(mine.note)}</p>${call(n)}`;
  }
  PP.go = async who => {
    const a = (W.live || {}).alert; if (!a || going.busy) return "";
    going = { id: a.id, busy: who }; PP.draw();
    if (!phone.me && !phone.self && W.settings && W.settings.people.some(p => p.name === who)) PP.keep({ me: who });          // next time this name comes first
    const why = await W.post("/api/answer", { who, id: a.id });
    // Nothing is claimed here: the card changes when the watch itself reports who answered
    going = { id: a.id, note: why && `The watch does not know yet: ${why}. Please tap again.` }; PP.draw(); return why;
  };

  /* ---------- will a phone ring? ---------- */
  PP.net = (d, s) => d.net === 3 ? `The watch is on the WiFi ${s.wifi}.` : d.net === 2 ? `The WiFi ${s.wifi} has no internet right now.` : !d.net ? "The watch has no home WiFi yet."
    : d.why === "password" ? `The password for ${s.wifi} is not right.` : d.why === "missing" ? `The watch can't find the WiFi ${s.wifi}.` : `The watch is not on the WiFi ${s.wifi} right now. It keeps trying.`;
  PP.full = d => `Today's free messages are used up. No phone rings${d.full > 1 ? " until about " + PP.time(d.full) : ""}.`;
  PP.check = `<svg viewBox="0 0 24 24" role="img" aria-label="Done"><path d="M6 12.5l4 4 8-9"/></svg>`;
  /* One answer for Now and Setup, so that they never disagree. Nothing when the watch is silent. */
  PP.ready = d => {
    const s = W.settings, not = (why, go, button) => ({ text: "Not yet. " + why, go, button }); if (!s || d.state === "UNKNOWN" && !d.now) return { text: "" };
    if (d.demo) return { text: "Demo: no phone is rung." };
    const yes = s.people.filter(p => p.ok).map(p => p.name), no = s.people.map(p => p.name).filter(x => !yes.includes(x));
    if (!s.people.length) return not("Nobody is in the list yet.", 1, "Add names");
    if (d.motion === false) return not("The watch can't notice falls: its movement sensor does not answer.", "watch", "Look at the watch");
    if (d.net !== 3) return not(PP.net(d, s), 2, d.why === "password" ? "Type it again" : d.net ? "Check the WiFi" : "Choose the WiFi");
    if (d.full) return { ...not(PP.full(d)), bad: 1 };
    if (!d.ready) return not("Nobody has tested a phone yet.", 3, "Make the phones ring");
    return { good: 1, text: `Yes, ${yes.length ? "for " + list(yes) : PP.many(d.ready, "phone")}.${no.length ? ` Not tested yet: ${list(no)}.` : ""}` };
  };
  function ring(d) {
    const r = PP.ready(d);
    return r.text && `${r.good ? `<i class="done">${PP.check}</i>` : r.go || r.bad ? "<i>!</i>" : ""}<div><h2>Will a phone ring?</h2><p>${esc(r.text)}</p></div>${r.go ? `<a class="btn" href="#setup/${r.go}">${r.button}</a>` : ""}`;
  }

  /* ---------- help ---------- */
  /* Always asks once more. Nothing counts in the first moment after that, so shaky hands alarm nobody. */
  PP.helpButton = (host, t) => {
    host.innerHTML = `<p role="alert"></p><div class="sheet"><h2 hidden></h2><button class="btn help"></button><button class="btn line no" hidden></button></div>`;
    const [note, box] = host.children, [title, yes, no] = box.children; let since = 0, timer;
    const arm = on => { clearTimeout(timer); since = on ? Date.now() : 0; if (on) timer = setTimeout(arm, 20000); host.classList.toggle("open", !!on); say(yes, on ? t.again : t.help); no.hidden = !on; title.hidden = !on || !t.ask; }, soon = () => Date.now() - since < 800;
    say(no, t.back); say(title, t.ask); arm(); host.onclick = e => { if ((e.target === no || e.target === host) && !soon()) arm(); }; host.onkeydown = e => { if (e.key === "Escape") arm(); };
    yes.onclick = async () => {
      if (!since) { say(note, ""); return arm(1); }
      if (soon()) return;
      arm(); yes.disabled = true; const why = await W.post("/api/sos", { who: phone.self ? W.live && W.live.name : phone.me }); yes.disabled = false;
      if (why) say(note, t.failed ? t.failed(why) : t.notSent); else scrollTo(0, 0);
    };
  };

  /* ---------- the page ---------- */
  let still = matchMedia("(prefers-reduced-motion: reduce)"), seen = false, raf = 0, last = 0, head = 0, eye, colour = "";
  PP.pages.now = {
    title: "PurePulse",
    mount(main) {
      main.innerHTML = `<section class="card" id="ring" role="status"></section><section class="card"><h2>Today</h2><div class="log" id="today"></div></section>`;
      eye = new IntersectionObserver(e => { seen = e[e.length - 1].isIntersecting; if (seen && !raf) raf = requestAnimationFrame(frame); }); eye.observe($("wave"));
    },
    unmount() { eye.disconnect(); seen = false; },
    update(d) {
      const live = d.state !== "UNKNOWN" && d.finger;
      $("read").hidden = !live; $("ring").hidden = d.state === "ALERT" || !ring(d);
      if (live) {
        const any = d.hr || d.spo2, early = d.progress < 100, wait = early ? "Measuring" : "Not clear", soft = d.sure || !any ? "" : d.state === "CANT_MEASURE" && d.reason !== "measuring" ? "The signal is not clear" : "First estimate";
        $("read").classList.toggle("soft", !!soft); put($("soft"), !any && early ? `<progress max="100" value="${+d.progress}" aria-label="Measuring"></progress>` : soft);
        put($("hr"), d.hr ? `<b>${Math.round(d.hr)}</b>beats a minute` : wait); put($("o2"), d.spo2 ? `<b>${Math.round(d.spo2)}%</b>` : wait);
        $("beat").style.animationDuration = (d.hr ? 60 / d.hr : 0) + "s";          // the heart beats as fast as the real one
        colour = getComputedStyle($("wave")).color;
      }
      put($("ring"), ring(d)); $("ring").className = $("ring").querySelector(".btn") ? "card warn" : "card";
      const day = new Date().toDateString(), rows = W.log.filter(e => new Date(e.t * 1000).toDateString() === day && e.kind !== "finger_off").slice(-3).reverse();
      put($("today"), rows.length ? PP.events(rows, d.name || "Mum") : "<p>Nothing has happened today.</p>");
    },
  };

  /* The pulse line: 25 points a second, drawn at most 30 times a second and only while it can be seen */
  function frame(t) {
    raf = seen ? requestAnimationFrame(frame) : 0;
    const c = $("wave"), gap = t - last; if (!c || !c.clientWidth || gap < (still.matches ? 1000 : 32)) return;
    last = t; head += Math.min(gap, 200) / 40;
    const behind = W.pos - head; if (behind < 0 || behind > 45 || still.matches) head = W.pos - 15;     // the points arrive in bunches, so play them a little late
    const w = c.clientWidth, h = c.clientHeight, r = Math.min(2, devicePixelRatio || 1), n = Math.min(150, Math.round(w / 2.4)), end = w - 12, g = c.getContext("2d"), start = W.pos - W.wave.length;
    if (c.width !== Math.round(w * r)) { c.width = Math.round(w * r); c.height = Math.round(h * r); }
    g.setTransform(r, 0, 0, r, 0, 0); g.clearRect(0, 0, w, h);
    const fade = g.createLinearGradient(0, 0, w * .3, 0); fade.addColorStop(0, colour.replace(")", ", 0)")); fade.addColorStop(1, colour);
    g.strokeStyle = fade; g.fillStyle = colour; g.lineWidth = 3.2; g.lineJoin = g.lineCap = "round"; g.beginPath();
    let y = h / 2;
    for (let i = 0; i <= n; i++) { y = h * .52 - (W.wave[Math.floor(head) - n + i - start] || 0) / 100 * h * .42; g.lineTo(i === n ? end : Math.max(0, (i - head % 1) / (n - 1) * end), y); }
    g.stroke(); g.beginPath(); g.arc(end, y, 5.5, 0, 7); g.fill();
  }
})();
