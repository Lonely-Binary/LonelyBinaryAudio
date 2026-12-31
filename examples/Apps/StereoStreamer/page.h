// The web page of the Stereo Streamer, kept in the program memory.
const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Stereo Streamer</title>
<style>
:root{--teal:#117A80;--line:#d9e2e3;--soft:#f3f7f7;--ink:#1c2526;--dim:#5d6b6d}
*{box-sizing:border-box}
body{font:17px/1.45 system-ui,-apple-system,"Segoe UI",sans-serif;color:var(--ink);margin:0;background:#fff}
main{max-width:40em;margin:0 auto;padding:1em}
h1{font-size:1.3em;margin:.2em 0}
h2{font-size:1.05em;margin:1.4em 0 .4em}
.dim{color:var(--dim);font-size:.9em}
.card{border:1px solid var(--line);border-radius:12px;padding:1em;margin:.8em 0}
.title{font-size:1.15em;font-weight:600;overflow-wrap:anywhere;min-height:1.5em}
.row{display:flex;align-items:center;gap:.6em;flex-wrap:wrap}
button{font:inherit;border:1px solid var(--line);background:#fff;border-radius:8px;padding:.45em .9em;cursor:pointer;color:var(--ink)}
button.on,button.go{background:var(--teal);border-color:var(--teal);color:#fff}
button.small{padding:.2em .6em}
input[type=range]{flex:1;min-width:8em;accent-color:var(--teal)}
input[type=text],input[type=password],input[type=url]{font:inherit;padding:.4em;border:1px solid var(--line);border-radius:8px;width:100%;margin:.2em 0}
ul{list-style:none;padding:0;margin:0}
li{display:flex;align-items:center;gap:.5em;padding:.45em 0;border-top:1px solid var(--line)}
li .name{flex:1;overflow-wrap:anywhere;cursor:pointer}
.star{cursor:pointer;font-size:1.2em;color:#bbb;border:0;background:none;padding:0 .2em}
.star.on{color:#d39b00}
.err{color:#a33}
details{margin:1em 0}
summary{cursor:pointer;color:var(--teal)}
.hide{display:none}
</style></head><body><main>
<h1 id="roomname">Stereo Streamer</h1>
<div class="dim" id="sub"></div>

<div class="card">
  <div class="row" id="sources">
    <button data-s="music">Music</button><button data-s="radio">Radio</button><button data-s="line">Line in</button>
  </div>
  <p class="title" id="title"></p>
  <p class="err" id="error"></p>
  <div class="row" id="transport">
    <button id="prev">&#9664;&#9664;</button><button id="toggle" class="go">Pause</button><button id="next">&#9654;&#9654;</button>
    <button id="fav" class="star" title="Favorite">&#9733;</button>
  </div>
  <p class="dim hide" id="followNote"></p>
</div>

<h2>Rooms</h2>
<div class="card"><ul id="rooms"></ul>
<p class="dim" id="roomsNote">Other Stereo Streamers on this Wi-Fi appear here. Tick a room to make it play along with this one.</p></div>

<div id="musicBox">
<h2>Songs <span class="dim" id="count"></span></h2>
<div class="card">
  <input type="file" id="files" accept=".mp3,.wav" multiple>
  <div class="dim" id="upload">Add .mp3 or .wav files. For many songs a card reader is faster.</div>
  <ul id="songs"></ul>
</div></div>

<div id="radioBox">
<h2>Stations</h2>
<div class="card"><ul id="stations"></ul>
  <details><summary>Add a station</summary>
  <input type="text" id="stName" placeholder="Name" maxlength="40">
  <input type="url" id="stUrl" placeholder="http://... (an MP3 stream)">
  <button id="stAdd">Add</button></details>
</div></div>

<details><summary>This room</summary>
  <label>Name <input type="text" id="rename" maxlength="28"></label><button id="renameGo">Save</button>
  <p><label><input type="checkbox" id="quiet"> Do not speak the address after joining the Wi-Fi</label></p>
</details>
<details><summary>Wi-Fi</summary>
  <input type="text" id="ssid" placeholder="Wi-Fi name" list="nets"><datalist id="nets"></datalist>
  <input type="password" id="pass" placeholder="Password">
  <div class="row"><button id="wifiGo" class="go">Save and join</button><button id="scan">Show networks nearby</button></div>
  <p class="dim" id="wifiNote"></p>
</details>
<details><summary>Sync details</summary><pre class="dim" id="sync"></pre></details>
<p class="dim" id="version"></p>
</main>
<script>
var st = {}, rooms = [], me = '';
function $(id) { return document.getElementById(id); }
function api(path, base) { return fetch((base || '') + path).then(function (r) { return r.json(); }); }
function cmd(c, extra, base) {
  var body = new URLSearchParams(Object.assign({c: c}, extra || {}));
  return fetch((base || '') + '/api/command', {method: 'POST', body: body}).then(refresh);
}
function el(tag, text, cls) { var e = document.createElement(tag); if (text != null) e.textContent = text; if (cls) e.className = cls; return e; }

function drawState() {
  $('roomname').textContent = st.name;
  $('sub').textContent = 'http://' + st.host + '.local';
  $('version').textContent = 'Stereo Streamer ' + st.version;
  var f = st.following;
  document.querySelectorAll('#sources button').forEach(function (b) { b.className = !f && b.dataset.s == st.source ? 'on' : ''; b.disabled = !!f; });
  $('title').textContent = st.title || (f ? '' : 'Nothing playing');
  $('error').textContent = f ? (st.linked ? '' : 'Looking for the playing room...') : st.error;
  $('transport').className = f || st.source == 'line' ? 'row hide' : 'row';
  $('toggle').textContent = st.playing ? 'Pause' : 'Play';
  $('fav').className = 'star' + (st.favorite ? ' on' : '') + (st.source == 'music' ? '' : ' hide');
  $('followNote').className = f ? 'dim' : 'dim hide';
  $('followNote').innerHTML = '';
  if (f) {
    var a = el('a', 'Open the playing room'); a.href = 'http://' + f + '/';
    var b = el('button', 'Play on its own', 'small'); b.onclick = function () { cmd('follow', {name: ''}); };
    $('followNote').append('This room follows ' + f + '. ', a, ' ', b);
  }
  $('musicBox').className = !f && st.source == 'music' ? '' : 'hide';
  $('radioBox').className = !f && st.source == 'radio' ? '' : 'hide';
  $('count').textContent = st.songs ? '(' + st.songs + ')' : '';
  if (document.activeElement != $('rename')) $('rename').value = st.name;
  $('quiet').checked = st.quiet;
  var s = st.sync;
  $('sync').textContent = 'clock offset ' + s.offsetUs + ' us, round trip ' + s.rttUs + ' us\n' +
    'timing error ' + (s.errorSamples / s.rate * 1000).toFixed(2) + ' ms, samples added ' + s.inserted + ', removed ' + s.dropped + '\n' +
    'frames played ' + s.played + ', late ' + s.late + ', gaps ' + s.gaps + ', waiting ' + s.waiting + ', moved ' + s.rebased + ', not sent ' + s.sendSkipped;
}
function drawRooms() {
  var ul = $('rooms'); ul.textContent = '';
  var mine = el('li'); mine.append(el('span', st.name + ' (this room)', 'name'), slider(st.volume, ''));
  ul.appendChild(mine);
  rooms.forEach(function (r) {
    var li = el('li'), box = document.createElement('input'), base = 'http://' + r.ip;
    box.type = 'checkbox'; box.checked = r.leader == st.id; box.disabled = !!st.following;
    box.onchange = function () { cmd('follow', {name: box.checked ? st.ip : ''}, base); };
    var name = el('a', r.name, 'name'); name.href = base + '/';
    li.append(box, name, slider(r.volume, base));
    ul.appendChild(li);
  });
  $('roomsNote').className = rooms.length ? 'hide' : 'dim';
}
function slider(value, base) {
  var s = document.createElement('input'); s.type = 'range'; s.min = 0; s.max = 100; s.value = value;
  s.onchange = function () { cmd('volume', {value: s.value}, base); };
  return s;
}
var songCount = -1;
function drawSongs(list) {
  var ul = $('songs'); ul.textContent = '';
  list.sort(function (a, b) { return a.name.localeCompare(b.name); }).forEach(function (s) {
    var li = el('li'), star = el('button', '\u2605', 'star' + (s.favorite ? ' on' : '')), name = el('span', s.name, 'name'), del = el('button', 'Delete', 'small');
    star.onclick = function () { cmd('favorite', {name: s.name, value: s.favorite ? 0 : 1}).then(loadSongs); };
    name.onclick = function () { cmd('play', {name: s.name}); };
    del.onclick = function () { if (confirm('Delete ' + s.name + '?')) cmd('delete', {name: s.name}).then(loadSongs); };
    li.append(star, name, del); ul.appendChild(li);
  });
}
function loadSongs() { return api('/api/songs').then(drawSongs); }
function loadStations() {
  return api('/api/stations').then(function (list) {
    var ul = $('stations'); ul.textContent = '';
    list.forEach(function (s, i) {
      var li = el('li'), name = el('span', s.name, 'name'), del = el('button', 'Remove', 'small');
      if (i == st.station && st.source == 'radio') name.style.fontWeight = '600';
      name.onclick = function () { cmd('station', {value: i}).then(loadStations); };
      del.onclick = function () { if (confirm('Remove ' + s.name + '?')) cmd('delstation', {value: i}).then(loadStations); };
      li.append(name, del); ul.appendChild(li);
    });
  });
}
function refresh() {
  return api('/api/state').then(function (s) {
    st = s; drawState();
    if (s.songs != songCount) { songCount = s.songs; loadSongs(); }
    return api('/api/rooms');
  }).then(function (r) { rooms = r; drawRooms(); }).catch(function () {});
}
document.querySelectorAll('#sources button').forEach(function (b) { b.onclick = function () { cmd('source', {name: b.dataset.s}).then(loadStations); }; });
$('prev').onclick = function () { cmd('prev'); };
$('next').onclick = function () { cmd('next'); };
$('toggle').onclick = function () { cmd('toggle'); };
$('fav').onclick = function () { cmd('favorite', {name: st.title, value: st.favorite ? 0 : 1}).then(loadSongs); };
$('stAdd').onclick = function () { cmd('addstation', {name: $('stName').value, url: $('stUrl').value}).then(loadStations); $('stName').value = $('stUrl').value = ''; };
$('renameGo').onclick = function () { cmd('rename', {name: $('rename').value}); };
$('quiet').onchange = function () { cmd('quiet', {value: $('quiet').checked ? 1 : 0}); };
$('scan').onclick = function () {
  $('wifiNote').textContent = 'Looking...';
  api('/api/networks').then(function (n) { $('nets').textContent = ''; n.forEach(function (x) { var o = el('option'); o.value = x; $('nets').appendChild(o); }); $('wifiNote').textContent = n.join(', '); });
};
$('wifiGo').onclick = function () {
  fetch('/api/wifi', {method: 'POST', body: new URLSearchParams({ssid: $('ssid').value, pass: $('pass').value})});
  $('wifiNote').textContent = 'Joining. Listen for the address, or open http://' + st.host + '.local on that network.';
};
$('files').onchange = function () {
  var files = Array.from($('files').files), i = 0;
  function one() {
    if (i >= files.length) { $('upload').textContent = 'Done.'; $('files').value = ''; loadSongs(); return; }
    var x = new XMLHttpRequest(), form = new FormData(), f = files[i++];
    form.append('file', f, f.name);
    x.upload.onprogress = function (e) { $('upload').textContent = f.name + ' ' + Math.round(100 * e.loaded / e.total) + '% (' + i + ' of ' + files.length + ')'; };
    x.onload = function () { var r = {}; try { r = JSON.parse(x.responseText); } catch (e) {} if (r.ok) one(); else $('upload').textContent = f.name + ': ' + (r.error || 'failed'); };
    x.onerror = function () { $('upload').textContent = f.name + ': failed'; };
    x.open('POST', '/api/upload'); x.send(form);
  }
  one();
};
refresh().then(loadStations);
setInterval(refresh, 2000);
</script></body></html>
)HTML";
