# Nahrání firmwaru do M5Stack StopWatch C152

[Zpět k ovládání](../README.md) · [Hlavní program](../xIMU_xDeck/xIMU_xDeck.ino)

Stáhni [celý projekt jako ZIP](https://github.com/lukucz/bullseye-c152/archive/refs/heads/main.zip) a rozbal ho. Uvnitř ponech složku `xIMU_xDeck` se stejnojmenným souborem `xIMU_xDeck.ino` a všemi hlavičkami `.h`. Vyber si jeden z postupů níže. **Nahráním nahradíš dosavadní program v přístroji.** Pro běžné měření stačí hlavní program.

Připoj C152 **datovým kabelem USB-C**. Port poznáš podle toho, že po odpojení modulu zmizí a po připojení se zase objeví. V macOS hledej například `/dev/cu.usbmodem…`, v Linuxu `/dev/ttyACM0` a ve Windows `COM…`. Název desky se nemusí rozpoznat automaticky. Před nahráním zavři sériový monitor a polož modul na vodorovný stůl displejem nahoru, aby se po restartu mohl sám vynulovat.

## Arduino IDE

1. Podle [návodu M5Stack pro StopWatch](https://docs.m5stack.com/en/arduino/stopwatch/program) přidej v předvolbách Arduino IDE do pole **Additional boards manager URLs** adresu `https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json`. Ve správci desek nainstaluj **M5Stack 3.3.10**.
2. Ve správci knihoven nainstaluj **M5GFX 0.3.0** a **M5Unified 0.3.0**.
3. Otevři `xIMU_xDeck/xIMU_xDeck.ino`. Zvol desku **M5StopWatch**, port připojeného modulu a zkontroluj nastavení v tabulce.
4. Spusť **Ověřit** a pak **Nahrát**. Pokud se nahrávání nespustí, přidrž červené tlačítko asi dvě sekundy do rozsvícení zelené LED, pusť ho, znovu vyber port a opakuj nahrání. Pak přejdi ke [kontrole na stole](#kontrola-na-stole).

| Volba | Hodnota |
| --- | --- |
| PSRAM | OPI PSRAM |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| USB Mode | Hardware CDC and JTAG |
| USB CDC On Boot | Enabled |
| Upload Mode | UART0 / Hardware CDC |
| Upload Speed | 460800 na macOS a Linuxu, ve Windows ponech výchozí hodnotu |
| Erase All Flash Before Sketch Upload | Disabled |

## Arduino CLI

Nainstaluj [Arduino CLI](https://docs.arduino.cc/arduino-cli/installation/). Postup je vyzkoušený s verzí 1.5.1. Příkazy jsou pro Bash nebo zsh na macOS a Linuxu. Spusť je ze složky s hlavním README ve stejném okně terminálu. Knihovny se nainstalují do dočasného adresáře, takže se při překladu nepoužijí jiné kopie z Arduino IDE. Balíček desek se instaluje do standardního úložiště Arduino CLI.

```sh
work=$(mktemp -d "${TMPDIR:-/tmp}/bullseye.XXXXXX")
export ARDUINO_DIRECTORIES_USER="$work/arduino"
index_url='https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json'

arduino-cli core update-index --additional-urls "$index_url"
arduino-cli core install m5stack:esp32@3.3.10 --additional-urls "$index_url"
arduino-cli lib update-index
arduino-cli lib install --no-deps M5Unified@0.3.0 M5GFX@0.3.0

board='m5stack:esp32:m5stack_stopwatch:PSRAM=opi,FlashSize=16M,USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB,UploadSpeed=460800'
arduino-cli compile --fqbn "$board" --build-path "$work/build" ./xIMU_xDeck
arduino-cli board list
```

Z výpisu vyber port C152. V příkazu níže nahraď ukázkové `/dev/ttyACM0` skutečným portem. Před nahráním zavři případný sériový monitor.

```sh
port=/dev/ttyACM0
arduino-cli upload --fqbn "$board" --port "$port" \
  --input-dir "$work/build" --verify ./xIMU_xDeck
```

Pokud se port po restartu změnil, znovu spusť `arduino-cli board list` a uprav proměnnou `port`. Volitelně otevři sériový monitor, odešli znak `?` pro [diagnostiku napájení](napajeni.md) a monitor ukonči pomocí **Ctrl+C**.

```sh
arduino-cli monitor --port "$port" --config baudrate=115200
```

## Kontrola na stole

1. Polož C152 displejem nahoru na vodorovný stůl. Po restartu se má zobrazit terč. Během prvních 2,2 sekundy měření se přístroj může sám vynulovat, pokud je v klidu do 3° od vodorovné polohy.
2. Po ustálení stiskni **A**. Tečka má zezelenat uprostřed terče. Nadzvedni jeden okraj a vrať modul na stůl. Tečka se má vychýlit a po ustálení se vrátit do středu.
3. Tlačítkem **B** otevři nabídku a dotykem šipky se vrať k terči. Tím vyzkoušíš obě tlačítka i dotykovou vrstvu.

Při hlášce `CHYBA PAMETI DISPLEJE` zkontroluj volbu **OPI PSRAM** a program znovu přelož a nahraj. Krátké `CEKAM NA IMU` při startu je běžné. Pokud zůstávají pomlčky nebo vidíš `IMU NENALEZENO`, snímač neposkytuje platné údaje. Zkontroluj výběr desky a verze knihoven, pak přístroj restartuj. Před montáží ověř, že terč na pohyb reaguje.

## Testy bez desky

V kořeni repozitáře spusť následující příkaz. Potřebuješ kompilátor C++17 a shell, Arduino CLI se při těchto testech nepoužívá.

```sh
sh tests/run.sh
```

Pět testovacích programů ověřuje výpočet náklonu, časovač nečinnosti, ovládání nabídky, napájení s historií a samostatnou diagnostiku. Pro kontrolu skutečného snímače, dotyku a vibrací je potřeba C152.
