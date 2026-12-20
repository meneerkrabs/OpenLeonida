# ps5-runtime prototype: VISE C-ABI host

Dit is het eerste runtime-onderdeel voor de PS5-port: een platformonafhankelijke implementatie van `vise_host_api_v1` uit de VISE SDK, bedoeld om in een PS5-payload te draaien die later aan de game wordt gekoppeld.

Nu geimplementeerd:
- `log`, `register_tick`, `unregister_tick`, `query_capability`, `invoke_native` (gedelegeerd aan een backend), `is_menu_open`.
- Een tick-tabel met handle-generaties; ticks draaien op een snapshot zodat afmelden tijdens een tick veilig is.
- Backend-interface (`ps5_vise_backend_t`) voor de latere game-integratie: logging, native-invocatie, capabilities.

Nog te doen:
- De echte `ps5_vise_backend_t`: native hash -> PS5-handleradres (PS5-native-tabel), tick-aanroep vanuit de game-thread (via dezelfde hook die de menu-tick nu drijft), overlay-UI, input, config, VFS.
- Loader voor plugins die `vise_plugin_init`/`vise_plugin_shutdown` exporteert, of statische linkage in de payload.
