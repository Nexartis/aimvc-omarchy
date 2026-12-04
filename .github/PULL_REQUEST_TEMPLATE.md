## Summary

<!-- Describe what this PR changes and why. -->

## Type of Change

- [ ] Bug fix
- [ ] New feature / UX polish
- [ ] Visual skin / theme asset
- [ ] Packaging / distribution / CI
- [ ] Documentation

## Verification Checklist

- [ ] `./bin/test -V` passes 100% with 0 compiler warnings and 0 runtime QML warnings
- [ ] `/usr/lib/qt6/bin/qmllint -I src --unqualified disable src/Main.qml src/OmarchyUI/*.qml src/views/*.qml` passes cleanly
- [ ] `appstreamcli validate --no-net share/aimvc.metainfo.xml` passes with 0 warnings
- [ ] All new `qsTr(...)` / `tr(...)` strings synced in both `src/i18n/en.json` and `src/i18n/da.json`
- [ ] Live `./bin/qa-oaei` passes (if touching runtime, Bezz MCP/ACP, skins, cast, or playback)
- [ ] Security invariants preserved (`0600` atomic secret storage, `--` subprocess args, zero hardcoded secrets)
- [ ] Screenshot attached (for UI or visual skin changes)
