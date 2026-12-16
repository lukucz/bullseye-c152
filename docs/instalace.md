# Nahrání firmwaru do M5Stack StopWatch C152

[Zpět k ovládání](../README.md) · [Hlavní program](../xIMU_xDeck/xIMU_xDeck.ino)

Stáhni celý repozitář a případný ZIP rozbal. Uvnitř ponech složku `xIMU_xDeck` se stejnojmenným souborem `xIMU_xDeck.ino` a všemi hlavičkami `.h`. K počítači připoj C152 datovým kabelem USB-C. **Nahráním nahradíš dosavadní program v přístroji.** Pro běžné měření stačí hlavní program.

## Arduino IDE

1. Podle [návodu M5Stack pro StopWatch](https://docs.m5stack.com/en/arduino/stopwatch/program) přidej do Arduino IDE [index desek M5Stack](https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json). Ve správci desek nainstaluj **M5Stack 3.3.10**.
2. Ve správci knihoven nainstaluj **M5GFX 0.3.0** a **M5Unified 0.3.0**.
3. Otevři `xIMU_xDeck/xIMU_xDeck.ino`. Zvol desku **M5StopWatch**, port připojeného modulu a zkontroluj nastavení v tabulce.
4. Spusť **Ověřit** a pak **Nahrát**. Když se přístroj nepřepne do režimu nahrávání automaticky, přidrž červené tlačítko do rozsvícení zelené LED, pusť ho a znovu vyber port.

| Volba | Hodnota |
| --- | --- |
| PSRAM | OPI PSRAM |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| USB Mode | Hardware CDC and JTAG |
| USB CDC On Boot | Enabled |

Po restartu se objeví terč. Polož modul na stůl displejem nahoru a nech ho několik sekund v klidu. Pokud je při startu do 3° od vodorovné polohy, může si sám uložit nulu. Na jiné ploše nastav výchozí polohu tlačítkem **A**.

## Arduino CLI

Příkazy jsou pro Bash nebo zsh na macOS a Linuxu. Spusť je ze složky s hlavním README ve stejném okně terminálu. Ověřená verze Arduino CLI je 1.5.1. Knihovny se nainstalují do dočasného adresáře, takže se při překladu nepoužijí jiné kopie z Arduino IDE. Balíček desek se instaluje do standardního úložiště Arduino CLI.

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

Pokud se port po restartu změnil, znovu spusť `arduino-cli board list` a uprav proměnnou `port`. [Pro diagnostiku](napajeni.md) otevři sériový monitor a odešli znak `?`.

```sh
arduino-cli monitor --port "$port" --config baudrate=115200
```

## Testy bez desky

V kořeni repozitáře spusť následující příkaz. Potřebuješ kompilátor C++17 a shell, Arduino CLI se při těchto testech nepoužívá.

```sh
sh tests/run.sh
```

Pět testovacích programů ověřuje výpočet náklonu, časovač nečinnosti, ovládání nabídky, napájení s historií a samostatnou diagnostiku. Pro kontrolu skutečného snímače, dotyku a vibrací je potřeba C152.
