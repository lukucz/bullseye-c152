# Jak ověřit vypnutí C152

[Zpět k ovládání](../README.md) · [Nahrání firmwaru](instalace.md)

Po vypnutí klesalo na zkoušeném modulu napětí baterie. Bylo potřeba zjistit, jestli se přístroj sám probouzí a jestli se pokles projeví i bez programu s terčem. Kvůli tomu firmware ukládá historii napájení a součástí repozitáře je i samostatný měřicí program.

## Kontrola bez změny firmwaru

1. Odpoj USB a nech terč běžet alespoň 15 sekund. Otevři menu, klepni na vypínač a potvrď **Yes**. Můžeš také jednou krátce stisknout červené tlačítko.
2. Počkej 10 až 15 sekund. Pokud se vrátí terč nebo se objeví **Power off failed**, přístroj zůstal zapnutý. Kabel nech odpojený, protože připojení USB může přístroj probudit.
3. Při dalším zapnutí počkej zase 15 sekund a klepni na baterii. Zkontroluj, zda se v mezidobí neobjevily další starty.

[Správa napájení](../xIMU_xDeck/PowerManager.h) při vypnutí požádá čip M5PM1 o režim L0. Předtím pozastaví čtení snímače, zhasne displej a vypne zvuk i vibrace. Po uvolnění červeného tlačítka čeká přibližně 560 ms, aby napájecí čip mohl sám zpracovat dvojstisk. Nastavení registrů vychází z [testu výrobce](https://github.com/m5stack/M5StopWatch-PowerDemo/blob/main/tests/l0_shutdown/README.md).

## Čtení historie

Na displeji je až 30 událostí od nejnovější. Znakem **>** přejdeš ke starším a **<** k novějším. Modré napětí označuje připojené USB. Hodnota **-- mV** značí chybějící měření. Při označení **RAM** se alespoň jeden zápis nepodařilo uložit do trvalé paměti.

| Záznam | Význam |
| --- | --- |
| ON, ON button, ON USB | Start přístroje a případný zdroj probuzení. |
| Battery 8s | Kontrolní napětí po osmi sekundách provozu na baterii. Pro porovnání vybírej právě tyto řádky. |
| OFF key, OFF menu, OFF idle | Žádost o vypnutí tlačítkem, z nabídky nebo po nečinnosti. Zápis vzniká před samotným vypnutím. |
| OFF failed, Cancelled | Vypnutí selhalo nebo se přerušilo. Takový interval při srovnání vynech. |

Po připojení USB otevři sériový monitor na **115 200 baudů** a odešli `?`. Řádky `POWERLOG` se vypíšou od nejstaršího. `mv` je napětí baterie v mV a `ms` čas od daného startu. `BATDIAG` obsahuje živé hodnoty. Délku vypnutí si poznamenej zvlášť.

## Volitelný test bez terče

**[C152L0](../diagnostics/C152L0/C152L0.ino) je jiný program. Nahráním nahradíš BullsEye a displej zůstane černý i na USB.** Program zapisuje do řadiče M5PM1 jen u hardwarové revize `0x05` s firmwarem `0x54`. Nepoužívá M5Unified ani M5GFX. Má vlastní historii 24 událostí.

Pro překlad použij [stejné nastavení desky](instalace.md) a otevři `diagnostics/C152L0/C152L0.ino`. V Arduino CLI můžeš po přípravě proměnných `board`, `port` a `work` spustit tyto příkazy. Před každým nahráním zavři sériový monitor.

```sh
arduino-cli compile --fqbn "$board" --build-path "$work/diagnostika" ./diagnostics/C152L0
arduino-cli upload --fqbn "$board" --port "$port" \
  --input-dir "$work/diagnostika" --verify ./diagnostics/C152L0
```

1. Na USB otevři sériový monitor na **115 200 baudů**. Ověř v řádku `L0DIAG` údaje `hw=05 sw=54`, `ready=1` a `saved=1`. Pokud nesouhlasí, v testu nepokračuj. Pak odpoj USB. Po osmi sekundách program odečte devět hodnot napětí, uloží jejich medián a požádá o vypnutí.
2. Alespoň po dvou hodinách bez USB krátce stiskni červené tlačítko. Zapiš si čas. Program měření i vypnutí provede sám.
3. Asi o den později při podobné teplotě zopakuj krátký stisk. Vyčkej alespoň 15 sekund a připoj USB.
4. Znovu vyber aktuální port, otevři sériový monitor a pošli `?`. Porovnej `mv` ve dvou odpovídajících řádcích `L0LOG` s `event=off`, `samples=9`, `vin=0`, `try=1` a `ok=1`. První vzorek těsně po nabíjení do srovnání nezahrnuj.
5. Pro návrat k terči znovu nahraj [hlavní program](instalace.md).

Řádek `event=off` vzniká ještě před příkazem k vypnutí. Údaj `ok=1` potvrzuje úspěšnou přípravu napájecího čipu. Samotné vypnutí tím prokázané není. Vynech intervaly, ve kterých se objeví `failed`, `cancelled`, další pokus o vypnutí nebo neplánovaný start.

Při zkoušce na jednom C152 klesl medián ze **4,158 V na 4,058 V** mezi dvěma zapnutími v po sobě jdoucích dnech. V historii nebyl žádný další start. Pokles se tedy objevil i se samostatnou diagnostikou. Z rozdílu napětí nelze určit klidový proud ani ztrátu kapacity v procentech. Pro ověření odběru při vypnutí je potřeba měřit proud přímo v bateriové větvi.
