// Game executables the patch is built against. Any other binary: nothing is installed.
// EU4CP_KNOWN_BUILD(platform, sha256 of the executable, store, label); the store picks the Windows binding's rows
// (src/game/windows/WindowsSteam.inc for "steam").

EU4CP_KNOWN_BUILD("linux",
                  "af115d3b0e54a05eca0198ed569db90ca225728afda03b5ac4ded251520a7ce3",
                  "steam",
                  "EU4 1.37.5.0 Inca (491d), Steam, native Linux")
// GOG (installer 1.37.5.2, build 86607): the same game version and checksum; built without Steam. Its functions match
// the Steam build's except store, cloud, presence and DLC-ownership code (compared instruction by instruction).
EU4CP_KNOWN_BUILD("linux",
                  "6f1b501b9ff478890d6687dccee72e0618b2d296b2dd64bed2f595498dce95fb",
                  "gog",
                  "EU4 1.37.5.0 Inca (491d), GOG, native Linux")
// GOG Windows (installer 1.37.5.2, build 86512): eu4.exe TimeDateStamp 0x6915E11F, the build EU4Perf's patterns were
// made from.
EU4CP_KNOWN_BUILD("windows",
                  "d29cf745f245a5cdd74fe7b500599dddd4a61089affb04b02044056f23155319",
                  "gog",
                  "EU4 1.37.5.0 Inca (491d), GOG, Windows")
// Steam Windows (depot 236852, manifest 8981783487284195911; branch release_1.37.5, revision 835bfdf8): the same game
// version as GOG's, but its own build, with Steam-only members in some classes. Its rows: game/windows/WindowsSteam.inc.
EU4CP_KNOWN_BUILD("windows",
                  "9ad3efe1af169f40ee577f9dae5debbc87af6fb8b5450fb345ebf110dc4d771a",
                  "steam",
                  "EU4 1.37.5.0 Inca (491d), Steam, Windows")
