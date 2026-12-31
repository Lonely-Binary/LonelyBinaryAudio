// The web page of the Headset Player. One page does everything: the player, the song list,
// uploads, the Wi-Fi setup and the remote settings. It talks to the sketch through /api/...
#pragma once
#include <Arduino.h>

const char PAGE[] PROGMEM = R"PAGE(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Headset Player</title>
<style>
:root{--teal:#117A80;--line:#d9e2e3;--soft:#f3f7f7;--ink:#1c2526;--dim:#667476}
*{box-sizing:border-box}
body{font:16px/1.45 system-ui,-apple-system,"Segoe UI",sans-serif;color:var(--ink);margin:0;background:#fff}
main{max-width:44em;margin:0 auto;padding:1em}
h1{font-size:1.35em;margin:.3em 0 .8em}
h2{font-size:1.05em;margin:1.6em 0 .5em}
button,input,.btn{font:inherit}
button,.btn{background:var(--teal);color:#fff;border:0;border-radius:8px;padding:.5em .9em;cursor:pointer}
button.plain{background:none;color:var(--teal);padding:.3em .5em}
button:disabled{opacity:.5}
input[type=text],input[type=password],input[type=number],input[type=search]{border:1px solid var(--line);border-radius:8px;padding:.5em;width:100%}
.card{background:var(--soft);border-radius:12px;padding:1em}
.now{font-weight:600;overflow-wrap:anywhere;min-height:1.5em}
.row{display:flex;gap:.5em;align-items:center;flex-wrap:wrap;margin-top:.7em}
.row input[type=range]{flex:1;min-width:8em;accent-color:var(--teal)}
.dim{color:var(--dim);font-size:.9em}
.note{background:#fff7e0;border-radius:8px;padding:.7em;margin-bottom:1em}
#drop{border:2px dashed var(--line);border-radius:12px;padding:1em;text-align:center}
#drop.over{border-color:var(--teal);background:var(--soft)}
ul{list-style:none;padding:0;margin:.5em 0}
li{display:flex;align-items:center;gap:.3em;border-bottom:1px solid var(--line);padding:.35em 0}
li.on .name{color:var(--teal);font-weight:600}
.name{flex:1;overflow-wrap:anywhere;cursor:pointer}
.star{font-size:1.25em;line-height:1;color:#b9c4c5}
.star.fav{color:#e0a100}
.size{color:var(--dim);font-size:.85em;white-space:nowrap}
details{margin-top:1.4em}
summary{cursor:pointer;font-weight:600}
label{display:block;margin:.6em 0 .2em}
.three{display:grid;grid-template-columns:repeat(3,1fr);gap:.5em}
</style></head><body><main>
<h1>Headset Player</h1>
<div id="own" class="note" hidden>You are on the player's own network. To use the player at home without switching
networks, open <b>Wi-Fi</b> below and give it your Wi-Fi name and password.</div>

<div class="card">
  <div class="now" id="now">...</div>
  <div class="row">
    <button onclick="cmd('prev')" aria-label="Previous">&#9198;</button>
    <button id="pp" onclick="cmd('toggle')" aria-label="Play or pause">&#9654;</button>
    <button onclick="cmd('next')" aria-label="Next">&#9197;</button>
    <button id="nowfav" class="plain star" onclick="favNow()" aria-label="Favorite">&#9733;</button>
    <input id="vol" type="range" min="0" max="100" step="5" aria-label="Volume" onchange="cmd('volume',{v:this.value})">
    <span id="volv" class="dim"></span>
  </div>
</div>

<h2>Add songs</h2>
<div id="drop">
  <label class="btn" style="display:inline-block;margin:0">Choose files<input id="files" type="file" accept=".mp3,.wav" multiple hidden></label>
  <div class="dim" style="margin-top:.5em">or drop .mp3 / .wav files here. The music waits while a file is copied.<br>
  Many songs at once? A card reader is faster: put the files in the top folder of the card.</div>
  <div id="up" style="margin-top:.5em"></div>
</div>

<h2>Songs <span id="count" class="dim"></span></h2>
<input id="find" type="search" placeholder="Search" oninput="list()">
<div class="dim" style="margin-top:.4em">&#9733; marks a favorite: it comes up three times as often. Tap a name to play it.</div>
<ul id="songs"></ul>
<div id="free" class="dim"></div>

<details id="wifi"><summary>Wi-Fi</summary>
  <p class="dim" id="wifinow"></p>
  <label for="ssid">Wi-Fi name</label>
  <input id="ssid" type="text" list="nets" autocomplete="off" autocapitalize="none">
  <datalist id="nets"></datalist>
  <label for="pass">Password</label>
  <input id="pass" type="password" autocomplete="off">
  <div class="row"><button onclick="saveWifi()">Save and join</button>
  <button class="plain" onclick="scan(this)">Show networks nearby</button></div>
  <p id="wifimsg"></p>
</details>

<details><summary>Remote buttons</summary>
  <p class="dim">Headsets differ. If the buttons answer wrong: note the number shown here with no button pressed,
  then while holding CENTER, + and &minus;. Set "Released" a little below the first number, and the two limits
  halfway between the button numbers (CENTER is the lowest). Only headsets with the Android-style
  remote have working + and &minus; buttons.</p>
  <p>Reading now: <b id="adc">-</b></p>
  <div class="three">
    <div><label for="lr">Released above</label><input id="lr" type="number"></div>
    <div><label for="lc">CENTER below</label><input id="lc" type="number"></div>
    <div><label for="lp">+ below</label><input id="lp" type="number"></div>
  </div>
  <div class="row"><button onclick="saveRemote()">Save</button><span id="remmsg" class="dim"></span></div>
</details>
<p class="dim" id="ver" style="margin-top:2em"></p>
</main>
<script>
var S = {}, songs = [], seen = 0, filled = false;
function $(id) { return document.getElementById(id); }
function api(path, body) {
  return fetch(path, body ? {method: 'POST', body: new URLSearchParams(body)} : {}).then(function (r) { return r.json(); });
}
function cmd(c, more) { return api('/api/command', Object.assign({c: c}, more || {})).then(tick); }
function mb(bytes) { return (bytes / 1048576).toFixed(1) + ' MB'; }

function tick() {
  return api('/api/state').then(function (s) {
    S = s;
    $('now').textContent = !s.card ? 'No card' : s.song ? s.song : (songs.length ? 'Stopped' : 'No songs yet');
    $('pp').innerHTML = s.playing ? '&#9208;' : '&#9654;';
    $('nowfav').className = 'plain star' + (s.favorite ? ' fav' : '');
    if (document.activeElement !== $('vol')) $('vol').value = s.volume;
    $('volv').textContent = s.volume;
    $('own').hidden = !s.own;
    $('adc').textContent = s.remote < 0 ? 'this board has no remote input' : s.remote;
    $('wifinow').textContent = s.own ? 'Not joined to a Wi-Fi network yet.' : 'Joined to "' + s.ssid + '" as ' + s.ip + '.';
    $('ver').textContent = 'Headset Player ' + s.version;
    if (!filled) {
      filled = true;
      $('ssid').value = s.ssid;
      $('lr').value = s.levels[0]; $('lc').value = s.levels[1]; $('lp').value = s.levels[2];
      if (s.own) $('wifi').open = true;
      api('/api/free').then(function (f) { $('free').textContent = f.free + ' MB free on the card'; });
    }
    if (s.list !== seen) {
      seen = s.list;
      return api('/api/songs').then(function (l) { songs = l; list(); });
    }
    mark();
  }).catch(function () { $('now').textContent = 'The player does not answer (Wi-Fi off?)'; });
}

function mark() {
  var rows = $('songs').children;
  for (var i = 0; i < rows.length; i++) rows[i].className = rows[i].dataset.n === S.song ? 'on' : '';
}

function list() {
  var q = $('find').value.toLowerCase(), ul = $('songs'), favs = 0;
  ul.textContent = '';
  songs.forEach(function (s) {
    if (s.f) favs++;
    if (q && s.n.toLowerCase().indexOf(q) < 0) return;
    var li = document.createElement('li');
    li.dataset.n = s.n;
    var star = document.createElement('button');
    star.className = 'plain star' + (s.f ? ' fav' : '');
    star.innerHTML = '&#9733;';
    star.setAttribute('aria-label', 'Favorite');
    star.onclick = function () { cmd('favorite', {name: s.n, on: s.f ? 0 : 1}); };
    var name = document.createElement('span');
    name.className = 'name';
    name.textContent = s.n;
    name.onclick = function () { cmd('play', {name: s.n}); };
    var size = document.createElement('span');
    size.className = 'size';
    size.textContent = mb(s.s);
    var del = document.createElement('button');
    del.className = 'plain';
    del.innerHTML = '&#128465;';
    del.setAttribute('aria-label', 'Delete');
    del.onclick = function () { if (confirm('Delete "' + s.n + '" from the card?')) cmd('delete', {name: s.n}); };
    li.append(star, name, size, del);
    ul.appendChild(li);
  });
  $('count').textContent = songs.length + (favs ? ' (' + favs + ' favorites)' : '');
  mark();
}

function favNow() { if (S.song) cmd('favorite', {name: S.song, on: S.favorite ? 0 : 1}); }

function upload(files) {
  var queue = [], skipped = 0;
  for (var i = 0; i < files.length; i++) {
    if (/\.(mp3|wav)$/i.test(files[i].name)) queue.push(files[i]); else skipped++;
  }
  var done = 0, failed = [];
  function next() {
    if (!queue.length) {
      $('up').textContent = done + ' copied' + (failed.length ? ', failed: ' + failed.join('; ') : '') +
        (skipped ? ', ' + skipped + ' skipped (not .mp3 or .wav)' : '');
      tick();
      return;
    }
    var f = queue.shift(), x = new XMLHttpRequest(), form = new FormData();
    form.append('file', f, f.name);
    x.upload.onprogress = function (e) {
      $('up').textContent = 'Copying ' + f.name + ' ' + Math.round(100 * e.loaded / e.total) + ' % (' + queue.length + ' more)';
    };
    x.onload = function () {
      var r = {};
      try { r = JSON.parse(x.responseText); } catch (e) {}
      if (r.ok) done++; else failed.push(f.name + ': ' + (r.error || 'error'));
      next();
    };
    x.onerror = function () { failed.push(f.name + ': connection lost'); next(); };
    x.open('POST', '/api/upload');
    x.send(form);
  }
  next();
}
$('files').onchange = function () { upload(this.files); this.value = ''; };
var drop = $('drop');
drop.ondragover = function (e) { e.preventDefault(); drop.className = 'over'; };
drop.ondragleave = function () { drop.className = ''; };
drop.ondrop = function (e) { e.preventDefault(); drop.className = ''; upload(e.dataTransfer.files); };

function scan(button) {
  button.disabled = true;
  api('/api/networks').then(function (l) {
    var d = $('nets');
    d.textContent = '';
    l.forEach(function (n) { var o = document.createElement('option'); o.value = n; d.appendChild(o); });
    $('wifimsg').textContent = l.length ? l.length + ' networks found: tap the name box to pick one.' : 'No networks found.';
    button.disabled = false;
  });
}
function saveWifi() {
  var ssid = $('ssid').value.trim();
  api('/api/wifi', {ssid: ssid, pass: $('pass').value}).then(function () {
    $('wifimsg').textContent = ssid
      ? 'Saved. The player is joining "' + ssid + '" now and will say its address in the earphones. ' +
        'Join the same Wi-Fi with this device, then open that address or http://headset.local'
      : 'Wi-Fi forgotten.';
  });
}
function saveRemote() {
  api('/api/remote', {r: $('lr').value, c: $('lc').value, p: $('lp').value}).then(function (r) {
    $('remmsg').textContent = r.ok ? 'Saved' : 'Not saved: the numbers must rise from CENTER to + to Released.';
  });
}
setInterval(tick, 2000);
tick();
</script></body></html>)PAGE";
