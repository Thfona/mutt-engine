# Exact versions of every third-party dependency (TEC-008). docs/specs/mutt.md §7 lists them too.

set(MUTT_SDL3_URL "https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz")
set(MUTT_SDL3_HASH "SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427")

set(MUTT_JSON_URL "https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz")
set(MUTT_JSON_HASH "SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa")

set(MUTT_BOX2D_URL "https://github.com/erincatto/box2d/archive/refs/tags/v3.2.0.tar.gz")
set(MUTT_BOX2D_HASH "SHA256=ffec747b27a2267016f8d0240d658c82d187fb2271fa0f69fcbe53fbc067180d")

set(MUTT_LUA_URL "https://www.lua.org/ftp/lua-5.4.9.tar.gz")
set(MUTT_LUA_HASH "SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6")

set(MUTT_CATCH2_URL "https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz")
set(MUTT_CATCH2_HASH "SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d")

# SDL_shadercross has no releases, so it is pinned by commit (DEC-027).
set(MUTT_SHADERCROSS_REPOSITORY "https://github.com/libsdl-org/SDL_shadercross.git")
set(MUTT_SHADERCROSS_COMMIT "45ffcfb83004651755c816c196666d0d7456ee63")

# FreeType and HarfBuzz are parts of SDL_ttf. Its archive does not contain them, so they are pinned to the commits that
# the submodules of this release record.
set(MUTT_SDL3_TTF_URL "https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-3.2.2.tar.gz")
set(MUTT_SDL3_TTF_HASH "SHA256=63547d58d0185c833213885b635a2c0548201cc8f301e6587c0be1a67e1e045d")
set(MUTT_FREETYPE_URL "https://github.com/libsdl-org/freetype/archive/9973564cfa63763a3e4ac67c09147899539b1e07.tar.gz")
set(MUTT_FREETYPE_HASH "SHA256=026a05a49d114a1235d2926f4c03a9330e4b1a6efe7c217ec9607904c32907d4")
set(MUTT_HARFBUZZ_URL "https://github.com/libsdl-org/harfbuzz/archive/564bf9818a18709776856533829c0c04950773d6.tar.gz")
set(MUTT_HARFBUZZ_HASH "SHA256=a448dd6c22d8e1e1cf39438c662251c1f97f810b8780eed4a6d6ada948c99ddc")

set(MUTT_SDL3_MIXER_URL "https://github.com/libsdl-org/SDL_mixer/releases/download/release-3.2.6/SDL3_mixer-3.2.6.tar.gz")
set(MUTT_SDL3_MIXER_HASH "SHA256=21ae2d101350e0aae075383c01a51aa5a66f18bf87181fd83df1707926b50569")

# For the editor only.
set(MUTT_IMGUI_URL "https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1-docking.tar.gz")
set(MUTT_IMGUI_HASH "SHA256=055a0b9023905e7ad9c0852706a7b19ca4cc8a34e56f4b25732edb9d8efda961")

# Fonts for tests only.
set(MUTT_NOTO_SANS_URL "https://raw.githubusercontent.com/notofonts/notofonts.github.io/fbe71b8489db71939ab646f91dd3fb6e8d9cdc82/fonts/NotoSans/hinted/ttf/NotoSans-Regular.ttf")
set(MUTT_NOTO_SANS_HASH "SHA256=478c558ea716033cd60c03438f628dfa75694dcf6b5f6d505a2f05fd2b4f3823")
set(MUTT_NOTO_SANS_JP_URL "https://raw.githubusercontent.com/notofonts/noto-cjk/523d033d6cb47f4a80c58a35753646f5c3608a78/Sans/SubsetOTF/JP/NotoSansJP-Regular.otf")
set(MUTT_NOTO_SANS_JP_HASH "SHA256=dff723ba59d57d136764a04b9b2d03205544f7cd785a711442d6d2d085ac5073")
