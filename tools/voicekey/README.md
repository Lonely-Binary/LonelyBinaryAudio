# VoiceKey on the computer

The VoiceKey app (`examples/Apps/VoiceKey`) needs nothing installed to work as a microphone and
two keys. This folder adds the status light: light 2 on the board shows what your coding agent is doing.

| Light 2 | Meaning |
|---|---|
| blue, breathing | the agent is working |
| yellow, blinking | it is waiting for you (a permission, a question) |
| green | it finished its turn (goes out after a minute) |

## Install (macOS, Linux)

```bash
sh install.sh
```

It copies `voicekey-status` to `~/.local/bin` and adds hooks for the agents it finds:
Claude Code (`~/.claude/settings.json`) and Codex (`~/.codex/hooks.json`). A settings file is copied
to `<name>.before-voicekey` before its first change; nothing but the VoiceKey entries is touched.
`sh install.sh --remove` takes them out. Start a new agent session afterwards. Codex asks once to
trust new hooks: type `/hooks` in it.

By hand, any tool that can run a command on an event can drive the light:

```bash
voicekey-status working    # or: waiting, done, idle
```

It writes one line (`status working`) to the board's serial port, `/dev/cu.usbmodemVOICEKEY*` on a
Mac. With no board plugged in it does nothing.

## Talking

- **Claude Code**: type `/voice` once. Its default is to listen while Space is held on an empty
  prompt, which is what KEY1 does. If you use `/voice tap`, tell the board on its serial port:
  `set 1 talk SPACE`. To send as soon as you let go, set `"voice": {"enabled": true, "autoSubmit": true}`
  in `~/.claude/settings.json`.
- **Another dictation key**: `set 1 hold RIGHT_ALT`, `set 1 talk CTRL+T`, and so on. All commands are
  listed at the top of `VoiceKey.ino`.

Windows: the microphone and the keys work; `voicekey-status` and the installer are not written for it yet.
