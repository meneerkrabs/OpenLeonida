# Eindrapport offline integratie

Alle paden zijn relatief aan `integration/`. Vastlegging en herhaalcommando’s staan in [README.md](README.md). De eindcontrole gaf `CHECK OK`.

| Prioriteit | Status | Bewijs |
|---|---|---|
| P1 | GEDAAN | 19 canonieke bestanden bytegelijk. Alle 6.831 TSV-rijen gecontroleerd, 6.649 adressen en 182 overgeslagen. Vier suites met -O2 en ASan/UBSan. Per ronde runtime OK, adapter 273, deck 15.655, integratie 33.868/33.868. Ook de echte native_call.c draaide op arm64 met een lokale nephandler. Zie `build/host-nacontrole.log` en `build/herkomst.sha256`. |
| P2 | GEDAAN | Volledige link met 191 menuobjecten plus zes SDK-objecten. `build/ps5/LeonidaMenu_vise.elf` 2.567.320 bytes tegenover `build/ps5/LeonidaMenu_baseline.elf` 2.449.584 bytes, +117.736. `PS5 LINK OK`. |
| P3 | GEDAAN | Ook `build/ps5/LeonidaMenu_vise_bronboom.elf` linkt. Beide varianten bevatten uitsluitend R_X86_64_RELATIVE, 5.495 tegenover 5.478. Geen ongedefinieerde of dubbele sterke symbolen. Vijf geheugenfuncties elk één keer, geen directe zelfaanroep. De patch zonder define geeft dezelfde sectiegroottes als de ongepatchte build. Zie `build/ps5/audit-*/` en `build/beide.log`. |
| P4 | GEDAAN | Alle vereiste doelen in `Makefile.integration`. `tests/mutation_check.sh` detecteerde 8/8 in 18,11 s. De snelle link slaagde in 4,13 s. |
| P5 | GEDAAN | Herbouw vanaf lege build. Host 17,76 s. De PS5-run leverde beide ELF’s in de eerste run van 119,12 s. Daarna is de fout in het lezen van de referentietabel gecorrigeerd. De hercontrole op dezelfde ELF’s slaagde in 6,01 s. Eindcontrole 13,41 s. Zie `build/tijden.txt` en `build/check.log`. |

## Open punten en echte grenzen

1. Geen consolecontact of uitvoering. Ondersteuning van relocaties en beeldgrootte door de loader is onbekend.
2. De native, adressen, handles en Vector3-indeling zijn niet in het spel geverifieerd. De TSV markeert 6.825 kandidaten en zes eerder bewezen rijen.
3. De VISE-uitbreiding blijft stil zonder geconfigureerde Entity en expliciete start. De menustatus geldt als gesloten.
4. De frequentie van script_hook is onbekend. Bij de aangeleverde 3,3 ticks/s is maximaal 0,165 m/s haalbaar. Een stap boven 500 ms stopt de beweging.
5. Beschikbaarheid van de klok en een afsluitende script-tick zijn onbewezen. De plugin telt plaatsingspogingen ook bij mislukking.
6. De aangeleverde referentie-ELF heeft 112 bytes meer .text dan de opnieuw gebouwde baseline. De gemeten functiegrootte van pad_hook verschilt. De oorzaak is onbekend.
