/* Start-up, moving between the pages, the alarm sound, the demo strip and the helper screen. */
(function () {
  const { $, put, say, watch: W, phone } = PP;
  const ICON = { history: "M12 7.5V12l3 2M4.4 9.5a8 8 0 1 1-.2 4M4 5v4.6h4.6", now: "M8.6 6 9.4 2.8h5.2L15.4 6M8.6 18l.8 3.2h5.2l.8-3.2M6 6h12v12H6zM8 12.2h1.8l1.4-2.8 1.8 5 1.2-2.2H16", setup: "M4 7.5h8M18 7.5h2M4 16.5h2M12 16.5h8M15 4.5a3 3 0 1 1-.1 6 3 3 0 0 1 .1-6M9 13.5a3 3 0 1 1-.1 6 3 3 0 0 1 .1-6" };
  document.querySelectorAll("#tabs a, #set").forEach(a => a.insertAdjacentHTML("afterbegin", `<svg viewBox="0 0 24 24" aria-hidden="true"><path d="${ICON[a.hash.slice(1)]}"/></svg>`));
  PP.helpButton($("help"), { help: "Help", ask: "Ring the whole family?", again: "Yes, ring everyone", back: "No, go back", failed: why => `Not sent: ${why}. Please phone the family.` });
  $("logo").src = document.querySelector("link[rel=icon]").href;

  /* ---------- the alarm sound of an open page. The watch itself only vibrates ---------- */
  let audio, hush = 0;
  const wake = () => { try { if (phone.sound && !audio) audio = new (window.AudioContext || window.webkitAudioContext)(); if (audio && audio.state === "suspended") audio.resume(); } catch (e) { /* no sound here */ } };
  addEventListener("pointerdown", wake); addEventListener("keydown", wake);
  const loud = d => d.state === "ALERT" && d.alert && d.alert.id !== hush && phone.sound && audio && audio.state === "running";
  setInterval(() => {
    if (!loud(W.now())) return;
    [880, 660, 880].forEach((f, i) => { const o = audio.createOscillator(), g = audio.createGain(), t = audio.currentTime + i * .22; o.frequency.value = f; g.gain.setValueAtTime(.35, t); g.gain.exponentialRampToValueAtTime(.001, t + .2); o.connect(g).connect(audio.destination); o.start(t); o.stop(t + .21); });
    if (navigator.vibrate) navigator.vibrate([250, 120, 250]);
  }, 1500);

  /* ---------- the helper screen: one answer, one or two buttons, five languages ---------- */
  const T = () => PP.T[phone.lang], helper = () => phone.me || "Helper";
  PP.pages.helper = {
    title: "Helper",
    answer(d) {
      const t = T(), a = PP.answer(d), l = d.last || {}, fill = s => s.split("{n}").join(d.name || "Mum"), open = a.tone === "alert" || a.ask !== undefined;
      const k = open ? "ALERT" : a.tone === "watch" ? "POSSIBLE_CONCERN" : t[d.state] ? d.state : "UNKNOWN";
      const more = open ? d.state === "UNKNOWN" ? t.UNKNOWN[0] : d.alert && d.alert.sent ? t.ALERT[1] : "" : l.how === "answered" ? l.who === helper() ? t.thanks : "" : t[k][1] || "";
      return { tone: a.tone, urgent: a.urgent, ask: a.ask, say: fill(t[k][0]), why: fill(more) };
    },
    mount(main) {
      const t = T();
      main.innerHTML = `<div id="h-go"></div><div class="helpbox" id="h-help"></div><div class="langs">${Object.keys(PP.T).map(k => `<button class="btn" data-lang="${k}" lang="${k}" aria-pressed="${k === phone.lang}">${PP.T[k].name}</button>`).join("")}</div><a class="btn line" href="#now">${t.back}</a>`;
      PP.helpButton($("h-help"), t);
      main.onclick = async e => {
        const l = e.target.dataset.lang; if (l) { PP.keep({ lang: l }); return go(); }
        if (e.target.id === "h-check") { const why = await PP.go(helper()); if (why) say($("h-help").firstChild, T().notSent); }
      };
    },
    update(d) { put($("h-go"), d.state === "ALERT" || d.ask ? `<button class="btn main" id="h-check">${T().checking}</button>` : ""); },
  };

  /* ---------- pages ---------- */
  let page, name = "", started = false;
  function go() {
    const [want, part, me] = location.hash.slice(1).split("/");
    if (me && !phone.me && !phone.self) try { PP.keep({ me: decodeURIComponent(me) }); } catch (e) { /* a broken link */ }
    if (page && page.unmount) page.unmount();
    name = PP.pages[want] ? want : "now"; page = PP.pages[name];
    const main = $("main"), box = document.createElement("div"), help = name === "helper"; document.body.dataset.page = name;
    say($("title"), page.title);
    for (const e of [main, $("hero")]) { e.lang = help ? phone.lang : "en"; e.dir = help && T().rtl ? "rtl" : "ltr"; }
    document.querySelectorAll("#tabs a, #set").forEach(a => a.hash === "#" + name ? a.setAttribute("aria-current", "page") : a.removeAttribute("aria-current"));
    scrollTo(0, 0); main.focus({ preventScroll: true }); main.replaceChildren(box); page.mount(box, part); draw();
  }

  /* ---------- the big card and everything that follows the watch ---------- */
  const SCENES = { normal: "All is well", moving: "Moving hand", off: "No finger", low: "Low oxygen", fall: "Fall", sos: "Help button" };
  let shown = "", top = 0, demo = false;
  function draw() {
    if (!page) return;
    const d = W.now(), a = (page.answer || PP.answer)(d), body = document.body, live = W.live || {}, age = W.age();
    body.dataset.state = a.tone;
    body.classList.toggle("urgent", !!a.urgent);
    if (String(a.urgent || "") !== shown) { shown = String(a.urgent || ""); top = 0; if (a.urgent && a.urgent !== "lost") scrollTo(0, 0); }
    $("help").hidden = d.state === "ALERT"; say($("say"), a.say); say($("why"), a.why.trim()); say($("sent"), a.sent || ""); put($("act"), a.act || "");
    put($("hush"), a.act && loud(d) ? `<button class="btn line">Stop the sound on this phone</button>` : "");
    $("count").hidden = a.ask === undefined; if (a.ask !== undefined) { top = Math.max(top, a.ask); $("left").style.strokeDasharray = `${top && a.ask / top * 100} 101`; say($("secs"), +a.ask); }
    say($("fresh"), d.now ? age < 4 ? "Connected" : `Last news ${Math.round(age)} seconds ago` : "");
    document.title = (a.tone === "alert" ? a.say : name === "now" ? "PurePulse" : page.title + " | PurePulse");
    if (!!live.demo !== demo) {
      demo = !!live.demo;
      put($("demo"), demo ? `<details><summary><span><b>Demo.</b> These numbers are made up, no phone is rung.</span></summary><div>${Object.keys(SCENES).map(k => `<button class="btn" data-play="${k}">${SCENES[k]}</button>`).join("")}<button class="btn" data-play="">Press the red button</button><button class="btn" data-play="stop">Stop the demo</button></div></details>` : "");
    }
    if (demo) document.querySelectorAll("[data-play]").forEach(b => b.setAttribute("aria-pressed", b.dataset.play === live.demo));
    page.update(d);
    // The very first start leads straight into the names
    if (!started && W.settings) { started = true; if (name === "now" && !W.settings.people.length && !live.demo && !a.urgent) location.replace("#setup/1"); }
  }
  PP.draw = draw;
  $("demo").onclick = e => { const k = e.target.dataset.play; if (k === "") W.post("/api/press"); else if (k) W.post("/api/demo", { play: k }); };
  $("act").onclick = e => { const who = e.target.dataset.go; if (who) PP.go(who); };
  $("hush").onclick = () => { hush = (W.live.alert || {}).id; draw(); };

  addEventListener("hashchange", go); addEventListener("resize", draw);
  if (!location.hash && phone.helper) history.replaceState(null, "", "#helper");
  W.news = draw; setInterval(draw, 1000);                                     // also without news: that is how the page notices the silence
  go(); W.start();
})();
