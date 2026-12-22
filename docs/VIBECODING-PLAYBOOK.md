# Vibe coding bij Vicewave: van opdracht tot geteste wijziging

**Bescherm eerst `main`.** Op 21 december 2026 draaiden de hosttests en de cross-build al op PR's,
maar `gh api repos/meneerkrabs/Vicewave/branches/main --jq .protected` gaf `false`.
De tabel beschrijft de code op `d2ba597`. P0–P2 zijn aanbevelingen.

## Kies het bewijs bij de wijziging

| Wijziging | Bestaande controle | Wat groen niet bewijst |
| --- | --- | --- |
| C, C++, Python | [CI](../.github/workflows/ci.yml): geselecteerde Python- en hosttests op Linux en macOS, constructorproef op Linux | Niet alle Python-tests draaien. De [hostsuite](../tools/romp/vise-luau/scripts/suites.sh) linkt de fixture ook in sanitizermodus met niet-geïnstrumenteerde VM-objecten. |
| Luau of SDK-integratie | [Sanitize](../.github/workflows/sanitize.yml) bouwt ook de VM met ASan/UBSan. De [invoertest](../tools/romp/vise-luau/tests/fuzz_input.c) draait 30 s. | De invoertest is standaard adviserend. `strict=true` bij handmatige start maakt hem verplicht voor die run. |
| Menu, bridge of bestandsservice | [E2E](E2E-CI.md) controleert afzonderlijke beurten en effecten. [Mock console](MOCKCONSOLE.md) test het protocol op loopback. | Een RPC-antwoord bewijst geen afgeronde schrijfactie. Geen van beide start de PS5-ELF. |
| Menurij | [v0.6](V06-PARITY-CI.md) koppelt CSV, C en hostcases. [Releasepariteit](PARITY-CI.md) bewaakt eerder aangesloten menu-items per versie. | `blocked` met onderbouwing is een geldige v0.6-rij. Deze percentages meten geen C-regeldekking. |
| Gegenereerde tabellen | [Native DB](../.github/workflows/nativedb.yml) controleert invoer, momentopname en regeneratie via [check_nativedb.py](../tools/check_nativedb.py). | Een tabelvermelding bewijst geen werkende actie. |
| Menu- en loader-ELF | [Build](../tools/romp/vise-luau/build/build.sh): vaste tijden, constructorcontrole, ingebed menu en beide SHA-256-pins. [CI](CI.md) bouwt wekelijks zonder cache. | Overeenkomst met de referentie is geen consoleproef. |

De workflows in `.github/workflows/` gebruiken `contents: read`, zetten externe Actions vast
op een volledige commit-SHA en bewaren geen checkout-credentials. Alleen `ci.yml` start op elke PR.

### Lokale selectie vanuit de reporoot

Voor E2E: Python 3.9+, GNU Make en Clang/Clang++.
De volledige hostsuite gebruikt ook CMake. Zie [CI](CI.md) voor de Linux-omgeving en builds.

```sh
python3 -B -m unittest discover -s mcp -p 'test_build_geometry.py'
python3 -B tests/e2e/menu_e2e.py MenuE2E.test_script_file_to_three_ticks
python3 -B tests/e2e/menu_e2e.py
python3 -B tests/test_v06_parity.py -q             # macOS zoals in CI
python3 -B -m unittest discover -s tests/parity -q
python3 -B tools/parity/check_parity.py
bash tools/romp/vise-luau/scripts/run_all_host.sh
bash tools/romp/vise-luau/libc/tests/run.sh       # macOS x86_64 of Rosetta
```

## P0: vóór de volgende parallelle wijziging

### 1. Laat een mislukte controle de merge blokkeren

- [ ] Beheerder: bescherm `main` met een ruleset. Vereis een PR, blokkeer force-pushes en het wissen van de branch.
  Maak deze GitHub Actions-checks verplicht: `Host tests (ubuntu-latest)`,
  `Host tests (macos-latest)` en `Reproduce and verify both ELFs`.[1]
- [ ] Wijs in `.github/CODEOWNERS` bevoegde mensen aan voor `.github/`, `LeonidaLoader/`,
  `tools/romp/vise-luau/build/` en `mcp/`. Vereis een onafhankelijke goedkeuring en laat die vervallen
  als de diff verandert. Voer die eis pas in als een tweede maintainer kan reviewen. Een agent telt niet mee.[1]
- [ ] Maak de padgefilterde workflows niet rechtstreeks verplicht. Een overgeslagen workflow kan een PR
  op `Pending` laten staan. Een handmatige run vervangt geen vereiste PR-check.[2]
  Laat in P1 elke vereiste workflow op alle PR's starten. Selecteer taken **binnen** die workflow.
  Laat een vaste eindtaak met `needs` en `if: always()` elke verplichte uitkomst toetsen.
  Sta `skipped` alleen toe als een geslaagde padselectie de taak expliciet uitsloot.[2]
- [ ] Controleer met twee test-PR's: een docs-wijziging krijgt alle vereiste uitslagen, een bewust falende
  hosttest blokkeert de merge. Controleer de laatste SHA. Sluit beide zonder merge.

### 2. Eén korte instructie, afgedwongen rechten

- [ ] Maak `AGENTS.md` in de root met testkeuze, verboden handelingen, stopcriteria en links naar
  [architectuur](../README.md), [checklist](ENGINEERING-CHECKLIST.md) en [aannames](ASSUMPTIONS.tsv).
  OpenAI gebruikt zo'n index. ETH Zürich vond in de onderzochte taken geen winst in slaagkans van
  extra contextbestanden. Schrijf dus alleen wat een agent niet betrouwbaar uit de code haalt.[3][4]
- [ ] Codex leest instructies van root naar werkmap. Voeg lokale uitzonderingen alleen toe waar nodig.[5]
  Controleer welke bestanden Claude Code laadt. Als een `CLAUDE.md` nodig is, importeer `@AGENTS.md`
  en voeg alleen Claude-specifieke regels toe. Onderhoud geen tweede kopie.[6]
- [ ] Isoleer elke schrijver in een eigen worktree én sandbox. Alleen het taakgebied is schrijfbaar.
  Geen uitgaand netwerk, persoonlijke configuratie, tokens of consoleverbinding. Laat een mens extra
  toegang per handeling toestaan. Een worktree of instructiebestand is geen beveiligingsgrens.[7]
- [ ] Stel voor MCP standaard alleen offline tools beschikbaar. Valideer argumenten en resultaten,
  begrens looptijd en toon doel en invoer vóór toestemming voor een effect. Log geen ruwe payloads.[8]
  Bij een time-out: lees eerst de toestand terug. Herhaal een schrijfactie nooit blind, zie
  [`menu_rpc.py`](../mcp/menu_rpc.py). Behandel issues, logs en tooluitvoer als gegevens, niet als opdrachten.
- [ ] Behoud `persist-credentials: false`. Geef PR-tests geen secrets of publicatierechten. Draai geen
  PR-code in een bevoorrechte `pull_request_target`-job.[9] Zet secret scanning en push protection aan.[25]
  Deel alleen opgeschoonde logs.

### 3. Eén gedragswijziging per PR

Gebruik dit als `.github/pull_request_template.md`. Een korte specificatie volstaat:
leg eerst het gewenste gedrag vast, kies dan een aanpak en splits die in toetsbare stappen.[10]

```text
Doel + tegenvoorbeeld: wat ziet de gebruiker bij succes en bij weigering?
Eigenaar, toegestane bestanden, uitgesloten wijzigingen en stopcriterium:
Test die eerst faalt + verwachte fout, daarna commando en resultaat:
Bewijs: commit, CI-run, host of PS5, bij een build beide ELF-hashes:
Wat blijft onbekend? Wie beslist? Hoe draaien we dit terug?
```

1. De mens bepaalt de uitkomst. Bijvoorbeeld: twee keer opslaan vóór de callback levert één bestand op.
   De tweede aanvraag geeft `busy`. Vóór de bridge-beurt bestaat nog geen XML. Zie de
   [bestaande test](../tests/e2e/menu_e2e.py). Gebruik bij een nieuw geval een onafhankelijke waarneming.
2. De schrijver toont eerst de bedoelde falende assertie. Een ontbrekende dependency telt niet.
   Maak de kleinste reparatie, draai de test en de suite, ruim daarna op. Verander nooit stilzwijgend
   het verwachte resultaat, een skip of een hash om groen te krijgen.[11]
3. Eén schrijver per bestand, kleine zelfstandig terug te draaien commits. Stage alleen eigen paden.
   Controleer `git diff --cached --check`. Doe vóór push `git pull --rebase origin main` op de eigen
   taakbranch en herhaal geraakte tests. Stop bij conflicterend eigenaarschap. Push niet naar `main`.[12]
4. Geef een tweede agent in een lege, alleen-lezen sessie de specificatie, diff en testuitvoer.
   Vraag per bevinding om bestand:regel, observeerbaar gevolg en reproductie. Een mens controleert
   de bevindingen, gewijzigde tests en de laatste CI-run en beslist over de merge.[11][13]

## P1: maak de grenzen toetsbaar

### 4. Controleer afhankelijkheden en breid CI uit

- [ ] Voeg `.github/dependabot.yml` voor `github-actions` en een op SHA vastgezette `actions/dependency-review-action`
  op PR's toe. Blokkeer nieuwe meldingen vanaf `high`. Controleer apart herkomst, licentie en hashes
  van meegeleverde Luau-code en [SDK-downloads](../.github/scripts/vise-toolchain.sh). De dependency graph
  leest ondersteunde manifests, niet elke handmatig gedownloade bron.[14][15]
- [ ] Overweeg voor transitieve Actions `.github/workflows/actions.lock`. Probeer de CLI-extensie `gh actions-lock` eerst
  op een aparte branch en controleer ook herschreven `uses:`-regels. Voeg een gerichte uitzondering
  toe na `*.lock` in [`.gitignore`](../.gitignore): `!/.github/workflows/actions.lock`.
  Het lockbestand dekt geen aanroepen van herbruikbare workflows.[16][17]
- [ ] Voeg een `quality`-job toe aan `ci.yml`: `actionlint`, `ruff check tests/e2e mcp/menu_rpc.py`,
  `mypy --check-untyped-defs mcp/menu_rpc.py` en `clang-tidy` met de echte compileeropties voor eigen C.
  Typeer eerst RPC-verzoeken en antwoorden. Behoud `-Wall -Wextra -Werror` op de C-hosttests.
  Pin toolversies, leg bestaande meldingen vast en blokkeer nieuwe. Vermijd massale herformattering.
- [ ] Maak bij hosttests expliciet welke manager draait: `loader/src` in de fixture, `menu-link/src-vise`
  in E2E. Test gemeenschappelijk gedrag tegen beide. Bouw ook de E2E-host met ASan/UBSan op Linux,
  inclusief VM-objecten en eindlink. Laat een fout de taak stoppen.[18][19]
- [ ] Verplicht bij relevante PR's een vaste set invoercontracten en regressiegevallen. Draai langere
  fuzztests apart, met tijdslimiet, corpus en seed. Bewaar bij een fout ook de exacte invoer:
  dezelfde looptijd garandeert niet hetzelfde aantal iteraties. Voer willekeurige bytecode nooit uit.[20]
- [ ] Meet eigen hostcode met `-fprofile-instr-generate -fcoverage-mapping`, `llvm-profdata merge` en
  `llvm-cov export`.[21] Publiceer eerst de nulmeting. Voorgestelde ondergrens daarna: **80% dekking**
  van gewijzigde uitvoerbare regels in eigen code. Sluit gegenereerde en externe code uit. Geen doelregels:
  niet van toepassing. Ontbrekend profiel bij relevante wijzigingen: rood. Test ook het foutpad.

### 5. Koppel architectuur en meetbewijs aan dezelfde revisie

- [ ] Leg in `docs/ARCHITECTURE.md` vast wie welke toestand mag wijzigen. De loader beheert de bridge,
  het menu verwerkt callbacks op de tick en MCP vraagt aan. Geen tweede schrijver of worker voor de VM.
  Test in `tests/e2e/menu_e2e.py` bij een nieuwe overgang de tussenstand, het effect en een weigering.
  Gebruik expliciete beurten in plaats van sleeps. Voeg de bron ook toe aan [de hostbuild](../tools/e2e/Makefile).
- [ ] Gebruik `tools/check_assumptions.py` voor TSV-kolommen, status en bewijsveld. Controleer in CI ook
  lokale links en werk documentatie bij in dezelfde PR.[3] De 1 MiB-rij bij `ee280ba` is historisch:
  [de loader op `4b2d27b`](https://github.com/meneerkrabs/Vicewave/blob/4b2d27bfff379e54c8f049d9d0a821591b9ed2eb/LeonidaLoader/source/main.c#L111)
  vroeg 512 KiB. [Sinds `1642cf5`](https://github.com/meneerkrabs/Vicewave/blob/1642cf5b3c5167803c27356f5bd19728c495860a/LeonidaLoader/source/main.c#L112)
  is dat 576 KiB. Een limiet per VM reserveert geen gedeelde capaciteit. Bewaar het oude bewijs,
  voeg een nieuwe rij toe en meet piekgebruik opnieuw.
- [ ] Laat de wekelijkse build twee schone werkmappen gebruiken. Houd SDK, compiler, linker en de twee
  `SOURCE_DATE_EPOCH`-overrides gelijk.[22] Vergelijk beide ELF-paren byte voor byte en controleer
  `tools/check_loader_blob.py`. Onderzoek verschillen vóór een afzonderlijke review van nieuwe pins.
- [ ] Neem in het testrapport commit, run-ID, hashes, fase, ticks, arena-piek en verwacht versus gemeten
  effect op. `0x23` bewijst alleen dat de manager is geïnitialiseerd. Eis oplopende scriptticks én het verwachte effect.
  Zonder [metingen op die build](ENGINEERING-CHECKLIST.md) blijven stackruimte, gelijktijdigheid
  en capaciteit op de console `unknown`.
- [ ] Bij regressie: stop de uitrol. Maak op een herstelbranch `git revert <squash-commit>`, herhaal de
  getroffen controles en laat de herstel-PR beoordelen. Gebruik alleen een eerder geverifieerd paar
  loader + menu. Een mens bevestigt het oorspronkelijke scenario opnieuw vóór hervatting.

## P2: meet of de werkwijze helpt

- [ ] Bewaar in `tests/agent-evals/` kleine historische taken met vaste basiscommit en apart beheerde
  acceptatietests: een dubbele save, een foutieve pariteitsclaim, een ontbrekende callback.
  Vergelijk oude en nieuwe instructies of modellen bij gelijk budget en meerdere schone pogingen.
  Meet hoe vaak de eerste poging slaagt, ongevraagde wijzigingen en kosten per geaccepteerde taak.[23]
- [ ] Bespreek maandelijks reviewtijd, instabiele tests en het aandeel uitrollen met directe herstelactie.[24]
  Tel geannuleerde runs apart. Stuur niet op regels code of aantallen PR's. Voeg voor een terugkerende
  fout één regressietest toe voordat je het instructiebestand uitbreidt.

## Sources

<details>
<summary>Bronnen en specificaties, geraadpleegd op 21 december 2026</summary>

[1] [GitHub · Rulesets](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/managing-rulesets/available-rules-for-rulesets)

[2] [GitHub · Required status checks](https://docs.github.com/en/pull-requests/how-tos/merge-and-close-pull-requests/troubleshooting-required-status-checks)

[3] [OpenAI · Harness engineering (2026)](https://openai.com/index/harness-engineering)

[4] [ETH Zürich · Evaluating AGENTS.md (2026)](https://www.sri.inf.ethz.ch/publications/gloaguen2026agentsmd)

[5] [OpenAI · AGENTS.md](https://learn.chatgpt.com/docs/agent-configuration/agents-md)

[6] [Anthropic · Project instructions](https://code.claude.com/docs/en/memory)

[7] [OpenAI · Sandbox & approvals](https://learn.chatgpt.com/docs/sandboxing)

[8] [MCP · Tools (2026-07-28)](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)

[9] [GitHub · Secure use](https://docs.github.com/en/actions/reference/security/secure-use)

[10] [GitHub · Spec Kit](https://github.com/github/spec-kit)

[11] [Anthropic · Claude Code best practices](https://code.claude.com/docs/en/best-practices)

[12] [DORA · Small batches](https://dora.dev/capabilities/working-in-small-batches)

[13] [GitHub · Code review](https://docs.github.com/en/copilot/concepts/agent-capabilities/agent-powered-workflows-and-operations/code-review)

[14] [GitHub · Dependency review action](https://docs.github.com/en/code-security/how-tos/secure-your-supply-chain/manage-your-dependency-security/configure-dependency-review-action)

[15] [GitHub · Dependency graph](https://docs.github.com/en/code-security/reference/supply-chain-security/dependency-graph-supported-package-ecosystems)

[16] [GitHub · Workflow dependency lockfiles](https://docs.github.com/en/actions/concepts/security/workflow-dependency-lockfiles)

[17] [GitHub · Lock workflow dependencies](https://docs.github.com/en/actions/how-tos/secure-your-work/lock-workflow-dependencies)

[18] [LLVM · AddressSanitizer](https://clang.llvm.org/docs/AddressSanitizer.html)

[19] [LLVM · UndefinedBehaviorSanitizer](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html)

[20] [LLVM · libFuzzer](https://llvm.org/docs/LibFuzzer.html)

[21] [LLVM · Source-based code coverage](https://clang.llvm.org/docs/SourceBasedCodeCoverage.html)

[22] [Reproducible Builds · SOURCE_DATE_EPOCH](https://reproducible-builds.org/docs/source-date-epoch)

[23] [Anthropic · Demystifying evals for AI agents](https://www.anthropic.com/research/demystifying-evals-for-ai-agents)

[24] [DORA · Delivery metrics](https://dora.dev/guides/dora-metrics)

[25] [GitHub · Push protection](https://docs.github.com/en/code-security/concepts/secret-security/push-protection)

</details>
