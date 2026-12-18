# Third-party notices

DLUMA source and examples are covered by the root MIT license except where a file or dependency carries a different notice. Dying Light, its game data, and Steam are owned by their respective rights holders.

## Lua 5.4.8

Lua is included in `third_party/lua-5.4.8/` under its MIT license. The complete license is in `third_party/lua-5.4.8/LICENSE` and is copied into release packages as `LICENSE_LUA_5.4.8.txt`.

## .NET 10

Release packages include a private Microsoft .NET runtime and Windows Desktop runtime. Their license and third-party notices are copied from the pinned runtime installation into `dluma_runtime/licenses/dotnet/`. Keep both files when redistributing the complete runtime package.

## Nodify

The visual quest editor uses Nodify 7.3.0, copyright Miroiu Emanuel, under the MIT license. The complete notice is included with the quest editor in `Licenses/Nodify-MIT.txt` and `THIRD_PARTY_NOTICES.md`.

## Microsoft Edge WebView2

The Editor Wiki uses Microsoft.Web.WebView2 SDK 1.0.4314.35. Its SDK libraries and loader are distributed with the Microsoft copyright, license, and third-party notice in `dluma_runtime/editor-wiki/Licenses/`. The Microsoft Edge WebView2 Runtime is installed separately.

## Harmony

The Editor material-list compatibility fix uses Lib.Harmony 2.4.2 from NuGet
under the MIT license. Its license is included in the runtime as
`dluma_runtime/editor/Harmony-LICENSE.txt`.

## Game assets and mod content

The source-code license does not grant rights to Dying Light game data or to separately licensed mod content. Stock-derived menu and camera resources remain subject to their original rights, including `PakAssets/Camera/menubackgroundcameraactions_menu_lvl_new.scr`, `PakAssets/Camera/menuscreen3dplacement_menu_lvl_new.scr`, and the main-menu, options, and extras XUI resources. They are excluded from the project's MIT license. Confirm redistribution permission for these resources before publishing a package that includes them.

The startup illustration in `assets/editor-splash/startup.gif` contains Dying Light game artwork, characters, and Techland branding. These elements remain subject to their original rights and are excluded from DLUMA's MIT license. The theme palette in `assets/editor-theme/palette.json` is part of DLUMA.

`assets/splash/splash_player.png` and `assets/splash/splash_game.png` also contain Dying Light artwork and Techland branding. The artwork is excluded from DLUMA's MIT source-code license; all original rights are reserved by their respective holders. This notice does not grant new redistribution rights or imply Techland endorsement.

Check the ownership and license of any additional artwork, audio, or game content before adding it to a public source repository or Workshop item.
