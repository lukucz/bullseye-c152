# BullsEye C152 – digitální sklonoměr na vrtačku

Při vrtání z ruky se špatně hlídá sklon ve dvou směrech najednou. **BullsEye** promění [M5Stack StopWatch C152](https://docs.m5stack.com/en/arduino/stopwatch/program) v terč na zadní straně vrtačky. Stačí si uložit správný směr a při dalším otvoru vrátit tečku do středu. Čím blíž je cíli, tím rychleji přístroj pípá. V nastavené toleranci tečka zezelená a přístroj krátce zavibruje.

<p align="center">
  <img src="docs/bullseye.gif" width="306" alt="Montáž magnetického držáku na vrtačku Makita HP001G a nasazení modulu C152 s terčem">
  <br>
  Magnetický držák pro aku příklepovou vrtačku <strong>Makita HP001G (40 V max)</strong>
  <br>
  <a href="https://www.instagram.com/p/DhA32bpBOhk/"><strong>Podívat se na celé video na Instagramu</strong></a>
</p>

[STL, kusovník a montáž](STL/README.md) · [Nahrání firmwaru](docs/instalace.md) · [Přehled ikon](docs/ikony.png) · [Diagnostika napájení](docs/napajeni.md)

**Kde začít** · [Stáhni celý projekt jako ZIP](https://github.com/lukucz/bullseye-c152/archive/refs/heads/main.zip) a rozbal ho. Nejdřív [nahraj firmware](docs/instalace.md) a vyzkoušej měření na stole. Pak vytiskni držák a před lepením vyzkoušej, že se do pouzdra vejde i koncovka tvého kabelu USB-C.

## Držák pro Makitu HP001G

Adaptér zůstává na vrtačce. Pouzdro s C152 můžeš sejmout a zase nasadit. Čtyři páry magnetů ho přitáhnou k adaptéru a středicí lišta se dvěma různě tvarovanými kolíky určí jeho polohu.

Vytiskni [čtyři díly ve složce STL](STL/). Na sestavení potřebuješ **8 magnetů Ø 10 × 2,3 mm**, 4 zatavovací vložky M2,5 a dvě sady šroubů. Rámeček drží 4 šrouby M2,5 × 6 mm. U této Makity nahradily původní šrouby zadního krytu **4 nerezové šrouby 3,0 × 30 mm z Hornbachu**.

V [návodu k montáži](STL/README.md) najdeš rozměry vložek, nastavení tisku a postup, jak před lepením ověřit polaritu magnetů. Firmware běží na C152 i bez držáku. Tvar adaptéru vychází ze zadního krytu HP001G, u jiných modelů není usazení ověřené.

## První měření

K vyzkoušení stačí C152 a datový kabel USB-C. Modul má vestavěný pohybový senzor BMI270, displej, reproduktor i vibrační motorek. Po nahrání firmwaru pracuje samostatně, bez telefonu, Wi-Fi nebo účtu.

1. **Ulož výchozí směr.** Polož modul displejem nahoru na rovnou plochu, nech ho v klidu a stiskni **A**. Totéž udělá kruhová šipka vlevo nahoře. Nové nulování smaže oba nastavené úhly.
2. **Zkus změnit náklon.** Nadzvedni jeden okraj. Vlevo uvidíš odchylku v ose X, dole v ose Y. Při odchylce přes 15° ukáže oranžový oblouk na okraji terče, kam se tečka posunula.
3. **Vrať se na nulu.** Jakmile tečka zezelená, jsi v toleranci. Ta se vztahuje na celkovou úhlovou odchylku v obou osách dohromady. Výchozí hodnota je 1°.

Na vrtačce zkontroluj, že držák sedí bez vůle a osa vrtáku je kolmá k rovině displeje. Ve stejné poloze vrtačky pouzdro několikrát sejmi a znovu nasaď. Údaj by se měl po ustálení vracet ke stejné hodnotě.

## Jak zopakovat šikmý otvor

Chceš například několik otvorů se sklonem **15° v ose X**. Nejprve nastav vrtačku do výchozí polohy a v klidu ji vynuluj tlačítkem **A**. Pak zvol **B → Angle → Horizontal**, nastav **+15°** a potvrď **OK**. U dalšího otvoru už jen srovnej tečku na zelenou. Další stisk **A** by uložil novou nulu.

Obě osy lze nastavit nezávisle od −45° do +45° po jednom stupni. Pro osu Y vyber **Vertical**. Hodnotu měň tažením nebo tlačítky **−** a **+**. Na ukázce jsou nastavené oba úhly. Šipky vpravo označují cíl, velká bílá čísla zbývající odchylku.

![Náhled terče s cíli +15° a −5° a hlavní nabídky na C152](docs/displej.png)

| Ovládání | Co dělá |
| --- | --- |
| **B** nebo tři čárky | Otevře nabídku. V nastavení se tlačítky A, B nebo šipkou vrátíš o krok zpět. |
| Ručička | Přepíná toleranci mezi 0,6°, 1° a 1,5°. |
| Reproduktor | Přepíná potvrzovací tóny, zvukové navádění a ticho. |
| Vibrace a slunce | Zapneš či vypneš vibrace a nastavíš jas po 5 %. |
| Baterie | Zobrazí posledních 30 událostí napájení včetně napětí baterie. |
| Vypínač → **Yes** | Vypne přístroj. Funguje i krátký stisk červeného tlačítka. |

Při zapnutí zazní krátká znělka. Pokud v nabídce zvolíš ztišení, bude tichý i příští start. Přístroj si pamatuje režim zvuku, jas, vibrace a toleranci. Nulu a cílové úhly po zapnutí nastavuješ znovu.

## Co se při vývoji řešilo

- **Pohyb ruky.** Při rychlém přesunu může akcelerometr zaměnit zrychlení za náklon. [Filtr](xIMU_xDeck/Tilt.h) proto při pohybu víc spoléhá na gyroskop. V klidu zpřesní odhad podle gravitace a při nulování zprůměruje až 100 vzorků ze stejné polohy.
- **Čitelný terč.** Čtení senzoru běží odděleně od vykreslování. Při výpadku dat se místo posledního úhlu objeví pomlčky. U okraje terče se překreslí celý snímek, aby přes displej nezůstávala vodorovná čára.
- **Provoz na baterii.** Po třech minutách nečinnosti se přístroj vypne. Posledních deset sekund odpočítává na displeji. Dotyk, stisk A či B, změna orientace o více než 3° nebo připojení USB odpočet zruší. Na USB se přístroj automaticky nevypíná.

**Meze měření.** Na stole se po rychlém pohybu údaj vrátil do blízkosti původní nuly. Přesnost při vibracích běžící vrtačky zatím není ověřená. Úhel čti po ustálení. Při vrtání do stěny se může časem posunout směr kolem svislé osy, protože ho gyroskop nemá podle čeho opravit. Průběžně proto kontroluj nulu ve známé poloze. Zvolená tolerance určuje, kdy tečka zezelená. Sama o sobě nezaručuje přesnost vrtání.

## Pro vlastní úpravy

Začni v [hlavním programu](xIMU_xDeck/xIMU_xDeck.ino). Vlastní ikony se při překladu skládají z jednoduchých tvarů v souborech [ControlIcons.h](xIMU_xDeck/ControlIcons.h) a [MenuIcons.h](xIMU_xDeck/MenuIcons.h). Nahrávku úvodní znělky najdeš v [StartupMelody.h](xIMU_xDeck/StartupMelody.h).

[Nastavení](xIMU_xDeck/SettingsMenu.h), [výpočet náklonu](xIMU_xDeck/Tilt.h) i [časovač vypnutí](xIMU_xDeck/IdleShutdown.h) se dají testovat bez desky. V kořeni repozitáře spusť `sh tests/run.sh` s kompilátorem C++17.

Až budeš mít hotovo, klepni dole v menu na **v0.1 LuKu**. Otevře se [Brick Breaker](xIMU_xDeck/BrickBreaker.h). Pálku ovládáš náklonem, prstem nebo tlačítky A a B.

## Původ a licence

Nápad s terčem vychází z projektu [anetdev/bullseye](https://github.com/anetdev/bullseye). Orientace os odpovídá [ukázce M5Stack](https://github.com/m5stack/M5StopWatch-UserDemo/blob/main/main/hal/hal_imu.cpp). Při řešení vypínání pomohl [M5StopWatch-PowerDemo](https://github.com/m5stack/M5StopWatch-PowerDemo).

Kód projektu, modely STL, vlastní ikony, úvodní melodii včetně nahrávky i dokumentaci můžeš podle [licence 0BSD](LICENSE) kopírovat, upravovat a šířit i komerčně, bez povinného uvádění autora. Externí knihovny a odkazované projekty mají vlastní licence.
