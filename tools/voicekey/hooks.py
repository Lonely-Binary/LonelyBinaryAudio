#!/usr/bin/env python3
"""Adds (or with --remove, takes out) the VoiceKey status-light hooks in the settings of the coding
agents installed on this computer. Called by install.sh. Only entries that run voicekey-status are
ever touched; every other setting and hook is kept as it is."""
import json, os, shutil, sys

tool = sys.argv[1]
remove = '--remove' in sys.argv
home = os.path.expanduser('~')

# (folder that shows the agent is installed, settings file, {event: [(matcher or None, status)]})
AGENTS = [
    ('.claude', '.claude/settings.json', {
        'UserPromptSubmit': [(None, 'working')],
        'PreToolUse': [(None, 'working')],            # back to blue once a permission was answered
        'Notification': [('permission_prompt', 'waiting'), ('idle_prompt', 'waiting')],
        'Stop': [(None, 'done')],
        'SessionEnd': [(None, 'idle')],
    }),
    ('.codex', '.codex/hooks.json', {
        'UserPromptSubmit': [(None, 'working')],
        'PreToolUse': [(None, 'working')],
        'PermissionRequest': [(None, 'waiting')],
        'Stop': [(None, 'done')],
        'SessionEnd': [(None, 'idle')],
    }),
]


def ours(group):
    return any('voicekey-status' in h.get('command', '') for h in group.get('hooks', []))


for folder, path, events in AGENTS:
    if not os.path.isdir(os.path.join(home, folder)):
        continue
    path = os.path.join(home, path)
    data = {}
    if os.path.exists(path):
        try:
            data = json.load(open(path, encoding='utf-8'))
        except ValueError:
            print(f'{path}: not valid JSON, left alone')
            continue
        if not os.path.exists(path + '.before-voicekey'):
            shutil.copy(path, path + '.before-voicekey')
    hooks = data.setdefault('hooks', {})
    for event, entries in events.items():
        groups = [g for g in hooks.get(event, []) if not ours(g)]
        if not remove:
            for matcher, status in entries:
                group = {'hooks': [{'type': 'command', 'command': f'"{tool}" {status}'}]}
                if matcher:
                    group['matcher'] = matcher
                groups.append(group)
        if groups:
            hooks[event] = groups
        else:
            hooks.pop(event, None)
    if not hooks:
        data.pop('hooks')
    json.dump(data, open(path, 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    print(('removed from ' if remove else 'added to ') + path)
if not remove:
    print('Start a new session of the agent. Codex asks once to trust the new hooks: type /hooks in it.')
