/* Setup: a short checklist. Only the open step is unfolded. */
(function () {
  const { $, esc, put, say, list, at, watch: W, phone } = PP, android = /Android/.test(navigator.userAgent), KINDS = android ? ["Android", "iPhone"] : ["iPhone", "Android"];
  const APP = {                                                  // where to get ntfy, and how to make it loud
    iPhone: ["https://apps.apple.com/app/ntfy/id1625396347", `switch on "Critical alerts for max priority" in its settings. Then it sounds even when the phone is muted.`],
    Android: ["https://play.google.com/store/apps/details?id=io.heckel.ntfy", `switch on "Keep alerting for highest priority" in its settings, and "Instant delivery" in the menu of the new address.`],
  };
  const STATUS = `<p role="status"></p>`, button = (act, text, more = "") => `<button type="button" class="btn ${more}" data-do="${act}">${text}</button>`;
  const tick = (key, text) => `<label class="tick"><input type="checkbox" data-key="${key}">${text}</label>`, get = k => `<a class="btn" href="${APP[k][0]}">Get ntfy for ${k}</a>`, loud = k => `<p>${k}: in ntfy, ${APP[k][1]}</p>`;

  const STEPS = [
    [1, "Names", `<form id="f1"><label for="wearer">Who wears the watch?</label><input id="wearer" maxlength="20" autocomplete="off"><fieldset><legend>Who should it ring?</legend><div id="fam"></div>${button("add", "Add another person")}</fieldset>
      <fieldset id="mine"><legend>Who uses this phone?</legend><div id="me"></div></fieldset><label for="tel">Phone number of the wearer<small>For the Call button in an alert. Can stay empty.</small></label><input id="tel" type="tel" maxlength="20" autocomplete="off"><button class="btn main">Save</button>${STATUS}</form>`],
    [2, "Home WiFi", `<p id="net" role="status"></p><div id="wifi"></div>${STATUS}`],
    [3, "Make the phones ring", `<div id="offline"></div><ol><li><h3>Get the free app ntfy</h3>${get(KINDS[0])}</li>
      <li><h3>Add the secret address</h3>${android ? `<a class="btn" id="direct">Add it to ntfy</a><p>Or tap + in ntfy and type this. Keep it in the family.</p>` : "<p>In ntfy, tap + and type this. Keep it in the family.</p>"}<p class="code" id="topic"></p>${button("copy", "Copy the address")}</li>
      <li><h3>Make it loud</h3>${loud(KINDS[0])}<details><summary>On ${KINDS[1]}</summary>${get(KINDS[1]) + loud(KINDS[1])}</details></li>
      <li><h3>Try it</h3><p>When a phone rings, tap your name in the message.</p>${button("test", "Ring all phones now", "main") + STATUS}<ul id="oks"></ul></li>
      <li><h3>Do the same on every phone</h3><a class="btn" id="wa">Send these steps by WhatsApp</a><a class="btn" id="sms">Send these steps by SMS</a></li></ol>`],
    [4, "Telegram, a second way", `<div id="tg"></div>${STATUS}`],
    ["watch", "The watch", `<p>To ask for help, hold the red button for 2 seconds. When the watch asks "Are you OK?", any press means OK.</p>${button("buzz", "Test vibration") + STATUS}<p id="parts"></p>${tick("silent", "Tell the family when the watch goes silent") + tick("daily", "A quiet message every evening that all is well")}<p id="knock"></p>`],
    ["phone", "This phone", tick("sound", "Sound an alarm while this page is open") + tick("helper", "Open with the helper screen") + `<a class="btn" href="#helper">Show the helper screen</a>`],
    ["demo", "Demo", `<p>Made-up numbers on every phone, to try things out. Meanwhile the watch looks after nobody.</p>${button("demo", "") + STATUS}`],
    ["clear", "Delete everything", `<p>Deletes names, readings and history. The WiFi and the secret address stay.</p>${button("clear", "Delete everything", "red") + STATUS}`],
  ];

  let filled, dirty, me, wifi, asked, tested, sure;
  const tell = (e, text) => say(e.closest(".step").querySelector("[role=status]:not([id])"), text);
  /* Asks the watch to do something. Its own words are shown when it says no. */
  const run = async (e, path, body, done) => { tell(e, "One moment."); const why = await W.post(path, body); tell(e, why ? `That did not work: ${why}.` : done); return !why; };

  /* ---------- names ---------- */
  const rows = () => [...document.querySelectorAll("#fam input")].map(e => e.value.trim());
  function family(names) {
    $("fam").innerHTML = names.map((v, i) => `<div class="row"><input maxlength="20" value="${esc(v)}" aria-label="Name ${i + 1}" autocomplete="off">${names[1] === undefined ? "" : button("drop" + i, "Remove")}</div>`).join("");
    $("fam").nextSibling.hidden = names.length > 5; owner();
  }
  function owner() {
    const radio = (v, text) => v && `<label class="tick"><input type="radio" name="me" value="${esc(v)}"${v === me ? " checked" : ""}>${esc(text)}</label>`;
    $("mine").hidden = !rows().some(v => v);                      // nothing to choose from yet
    put($("me"), rows().map(v => radio(v, v)).join("") + radio("*", ($("wearer").value.trim() || "The wearer") + " (wears the watch)"));
  }
  async function saveNames(form) {
    const names = [...new Set(rows().filter(Boolean))], wearer = $("wearer").value.trim();
    if (!wearer || !names.length) { (wearer ? $("fam").querySelector("input") : $("wearer")).focus(); return tell(form, wearer ? "Please type at least one name to ring." : "Please type who wears the watch."); }
    if (!await run(form, "/api/settings", { wearer, phone: $("tel").value.trim(), people: names.map(name => ({ name })) }, "Saved.")) return;
    PP.keep({ me: names.includes(me) ? me : "", self: me === "*" }); dirty = false; const done = steps(); open(done[2] ? done[3] ? 0 : 3 : 2, 1);
  }

  /* ---------- home WiFi ---------- */
  async function look() {
    const mine = wifi = { view: "look" }; let r; PP.draw();
    for (let i = 0; i < 20 && wifi === mine && $("wifi"); i++) { r = await W.get("/api/scan").catch(() => 0); if (r && !r.busy) break; await new Promise(go => setTimeout(go, 1000)); }
    mine.nets = ((r || {}).list || []).sort((a, b) => b.rssi - a.rssi).filter((x, i, all) => x.ssid && all.findIndex(y => y.ssid === x.ssid) === i).slice(0, 8); PP.draw();
  }
  function type(name) { wifi = { view: "form", name }; PP.draw(); $(name ? "pass" : "ssid").focus(); }
  function wifiPart(d, s, quiet) {
    if (d.net > 1 && wifi.sent) wifi = {};
    if (!d.net && !wifi.view && $("s2").open) look();
    const wait = wifi.sent && (Date.now() - wifi.sent < 2000 || d.net < 2 && !d.why), other = button("look", "Choose another WiFi", "line"), here = location.hostname === d.address || /\.local$/.test(location.hostname);
    say($("net"), wait ? `Connecting to ${wifi.name}. This can take a minute. If this phone loses the watch, choose the WiFi ${s.wifiName} again.` : quiet || PP.net(d, s) + (d.why === "missing" && d.net === 1 ? " Is it switched on and near? It must be a 2.4 GHz WiFi." : ""));
    put($("wifi"), wifi.view === "form" ? `<form id="f2"><label for="ssid">Name of the WiFi</label><input id="ssid" maxlength="32" autocomplete="off" autocapitalize="none" value="${esc(wifi.name)}"><label for="pass">Password</label><div class="row"><input id="pass" type="password" maxlength="63" autocomplete="off" autocapitalize="none">${button("peek", "Show")}</div><button class="btn main">Connect</button>${other}</form>`
      : wifi.view ? !wifi.nets ? "<p>Looking for networks.</p><progress></progress>" : `<h3>Which one is yours?</h3>${wifi.nets.map((x, i) => button("net" + i, `<span>${esc(x.ssid) + (x.open ? " (no password)" : "")}</span><svg viewBox="0 0 24 24" aria-hidden="true">${["M4 20v-4", "M12 20V11", "M20 20V5"].map((p, n) => `<path${x.rssi < [-99, -75, -62][n] ? ` class="off"` : ""} d="${p}"/>`).join("")}</svg>`, "pick")).join("") + button("look", "Look again", "line") + button("net", "Type another name", "line")}`
      : d.net > 1 ? (here || !d.address ? "" : `<p>Now put this phone back on the home WiFi. This page is then at</p><a class="btn code" href="http://${esc(d.address)}/#setup/3/${encodeURIComponent(phone.me)}">http://${esc(d.address)}</a><p>On many phones <a href="http://purepulse.local/#setup/3">http://purepulse.local</a> works too.</p>`) + button("open3", "Next: make the phones ring", "main") + other
      : button("again", "Type the password again", "main") + other);
  }
  async function connect(form) {
    const name = $("ssid").value.trim(); if (!name) return $("ssid").focus();
    if (await run(form, "/api/wifi", { ssid: name, pass: $("pass").value }, "")) { Object.assign(wifi, { name, sent: Date.now() }); PP.draw(); }
  }

  /* ---------- telegram, and the text to send on ---------- */
  function telegram(t) {
    const link = `https://t.me/${t.bot}?start=${t.code}`;
    return t.state === 1 ? "<p>Asking Telegram about the token.</p>" : t.state === 2 ? `<p>It works. Each person opens this link once and presses Start.</p><p class="code">${esc(link)}</p>${button("copy", "Copy the link")}<p>Joined: ${esc(list(t.chats)) || "nobody yet"}.</p>${button("notg", "Stop using Telegram", "line")}`
      : `<p>Only for families who use Telegram.</p><form id="f4"><label for="token">Write to @BotFather in Telegram, send /newbot, and paste its token here</label><input id="token" autocomplete="off" autocapitalize="none"><button class="btn">Save</button></form>${t.state ? "<p>Telegram refused this token. Please copy it again.</p>" : ""}`;
  }
  const letter = s => encodeURIComponent(`When ${s.wearer} falls, your phone can ring. Please do this once:\n1. Get the free app ntfy.\n${KINDS.map(k => `${k}: ${APP[k][0]}`).join("\n")}\n2. In ntfy, tap + and add this address: ${s.topic}\n3. Make it loud.\n${KINDS.map(k => `${k}: ${APP[k][1]}`).join("\n")}\n4. When a test message comes, tap your name in it.\nPlease keep the address in the family.`);

  /* ---------- the page ---------- */
  const steps = () => { const d = W.live; return { 1: W.settings.people.length > 0, 2: d.net === 3, 3: d.ready > 0, 4: W.settings.telegram.state === 2 }; };
  function open(k, jump) {
    asked = ""; document.querySelectorAll(".step").forEach(e => { e.open = e.id === "s" + k; });
    if (jump && $("s" + k)) { $("s" + k).firstChild.focus({ preventScroll: true }); $("s" + k).scrollIntoView(); }
  }
  const ACT = {
    async test(b) { tested = await run(b, "/api/test", {}, "Sending."); },
    buzz: b => run(b, "/api/buzz", {}, "The watch vibrates now."),
    async demo(b) { const on = W.live.demo; if (await run(b, "/api/demo", { play: on ? "stop" : "normal" }, "") && !on) location.hash = "#now"; },
    async clear(b) {
      if (!sure) { sure = Date.now(); b.textContent = "Tap again to delete everything"; } else if (Date.now() - sure > 600) { sure = 0; b.textContent = "Delete everything"; if (await run(b, "/api/clear", {}, "Everything is deleted.")) PP.keep({ me: "", self: false }); }
    },
    add() { dirty = true; family([...rows(), ""]); $("fam").lastChild.firstChild.focus(); },
    drop(b, i) { const r = rows(); r.splice(i, 1); dirty = true; family(r); },
    copy(b) {                                                    // works on plain http, where the newer way is not allowed
      const t = document.createElement("textarea"); t.value = b.previousElementSibling.textContent; t.readOnly = true; t.style.cssText = "position:fixed;top:0;opacity:0"; document.body.append(t); t.select(); t.setSelectionRange(0, 999);
      let ok; try { ok = document.execCommand("copy"); } catch (e) { /* then by hand */ } t.remove(); b.textContent = ok ? "Copied" : "Hold your finger on it to copy";
    },
    notg: b => run(b, "/api/telegram", { token: "" }, ""),
    look, again: () => type(W.settings.wifi), net(b, i) { type(b.dataset.do === "net" ? "" : wifi.nets[i].ssid); },
    peek(b) { const p = $("pass"), show = p.type !== "text"; p.type = show ? "text" : "password"; b.textContent = show ? "Hide" : "Show"; },
    open: (b, k) => open(k, 1),
  };

  PP.pages.setup = {
    title: "Setup",
    mount(main, part) {
      filled = dirty = tested = sure = 0; wifi = {}; asked = part || "?";
      main.innerHTML = `<p id="lead"></p><div class="group">` + STEPS.map(([k, name, html]) => `${k === "watch" ? `</div><h2>More</h2><div class="group">` : ""}<details class="step" id="s${k}" name="step"><summary>${k > 0 ? `<i id="i${k}"></i>` : ""}<span><b>${name}</b><small id="d${k}"></small></span></summary><div class="body">${html}</div></details>`).join("") + `</div><p class="hint">PurePulse is a student prototype, not a medical device. It can miss a fall.</p>`;
      main.onclick = e => { const b = e.target.closest("[data-do]"); if (b) { const [, name, i] = b.dataset.do.match(/(\D+)(\d*)/); ACT[name](b, +i); } };
      main.onsubmit = e => { e.preventDefault(); const f = e.target; f.id === "f1" ? saveNames(f) : f.id === "f2" ? connect(f) : run(f, "/api/telegram", { token: $("token").value.trim() }, ""); };
      main.oninput = e => { if (e.target.closest("#f1")) { dirty = true; if (e.target.name === "me") me = e.target.value; else owner(); } };
      main.onchange = async e => { const k = e.target.dataset.key, v = e.target.checked; if (k in phone) PP.keep({ [k]: v }); else if (k && !await run(e.target, "/api/settings", { [k]: v }, "Saved.")) e.target.checked = !v; };
    },
    update(n) {
      const s = W.settings, d = W.live, quiet = n.now ? "" : "Waiting for the watch."; if (!s || !d) return say($("lead"), quiet);   // quiet: old news is not shown as news
      const done = steps(), left = [1, 2, 3].filter(k => !done[k]), names = s.people.map(p => p.name), chats = s.telegram.chats || [], now = JSON.stringify([s.wearer, s.phone, names]), yes = [...new Set([...s.people.filter(p => p.ok).map(p => p.name), ...chats])];
      if (now !== filled && !dirty) { filled = now; $("wearer").value = s.wearer; $("tel").value = s.phone || ""; me = phone.self ? "*" : phone.me; family(names.length ? names : [""]); }
      if (asked) open(asked === "?" ? left[0] : asked, asked !== "?");
      say($("lead"), quiet || "Will a phone ring? " + PP.ready(n).text);
      const words = [, done[1] && list([s.wearer, ...names]), quiet || d.net > 0 && PP.net(d, s), done[3] && "Tested: " + (list(yes) || d.ready), ["Optional", "Checking the token", "Works", "Token refused"][s.telegram.state]];
      for (const k in done) { say($("d" + k), words[k] || "Not done yet"); $("i" + k).className = done[k] ? "done" : ""; put($("i" + k), done[k] ? PP.check : k); }
      wifiPart(d, s, quiet); put($("offline"), d.net === 3 ? "" : `<p>${esc(PP.net(d, s))}</p>${button("open2", "Go to step 2")}`); say($("topic"), s.topic);
      if (android) $("direct").href = `ntfy://ntfy.sh/${encodeURIComponent(s.topic)}?display=${encodeURIComponent(s.wearer)}`;
      $("wa").href = "https://wa.me/?text=" + letter(s); $("sms").href = "sms:?&body=" + letter(s);
      if (tested) tell($("oks"), [, "Sending.", "Sent. Every phone with ntfy should ring now.", "Not sent. Please check the WiFi in step 2."][d.test] || "");
      put($("oks"), names.map(n => `<li>${yes.includes(n) ? `<i class="done">${PP.check}</i><p><b>${esc(n)}</b>This phone rings.</p>` : `<i></i><p><b>${esc(n)}</b>Has not tapped a message yet.</p>`}</li>`).join("")); put($("tg"), telegram(s.telegram));
      const dead = [d.light === false && "the finger sensor", d.motion === false && "the movement sensor, so falls are not noticed", d.screen === false && "the display"].filter(Boolean), k = d.knock;
      say($("parts"), quiet || (dead.length ? `Not answering: ${list(dead)}.` : "All parts answer.") + (d.battery ? ` Battery ${Math.round(d.battery)}%.` : ""));
      say($("knock"), k ? `Last hard knock${at(k.t)}: ${(+k.hit).toFixed(1)} g, tilt ${Math.round(k.angle)} degrees, ${["drop", "still"].map(x => (k[x] ? "" : "not ") + x).join(", ")}. ${k.fall ? "Taken as a fall." : "Not taken as a fall."}` : "No hard knock so far.");
      document.querySelectorAll("[data-key]").forEach(e => { if (e !== document.activeElement) e.checked = e.dataset.key in phone ? phone[e.dataset.key] : s[e.dataset.key]; });
      say(document.querySelector("[data-do=demo]"), d.demo ? "Stop the demo" : "Start the demo");
    },
  };
})();
