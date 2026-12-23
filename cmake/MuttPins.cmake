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

# For the editor only.
set(MUTT_IMGUI_URL "https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1-docking.tar.gz")
set(MUTT_IMGUI_HASH "SHA256=055a0b9023905e7ad9c0852706a7b19ca4cc8a34e56f4b25732edb9d8efda961")
