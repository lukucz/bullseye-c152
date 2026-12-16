# Magnetický držák pro Makitu HP001G a M5Stack StopWatch C152

[Zpět na BullsEye C152](../README.md) · [Stáhnout celý projekt včetně STL jako ZIP](https://github.com/lukucz/bullseye-c152/archive/refs/heads/main.zip)

Adaptér R8 se připevňuje na zadní kryt vrtačky **Makita HP001G (40 V max)**. Na něm sedí odnímatelné pouzdro s měřidlem C152. Magnety přitáhnou obě části k sobě a dva různě tvarované kolíky na liště brání pootočení.

## Co vytisknout

Ze složky `STL` vytiskni **každý díl jednou**. Při společném importu zvol **čtyři samostatné objekty**. Soubory mají souřadnice v milimetrech a jsou už v tiskové poloze. Nech měřítko na 100 %, vypni automatické natáčení a rozmísti díly po podložce tak, aby se nepřekrývaly.

| Soubor | Rozměry X × Y × Z v mm | Poloha na podložce |
| --- | --- | --- |
| [01 · Adaptér Makita HP001G](01_Adapter_Makita_HP001G.stl) | 57,75 × 60,24 × 11,53 | Plochou s drážkou dolů, kapsami na magnety nahoru |
| [02 · Středicí lišta](02_Stredici_lista.stl) | 45,30 × 6,86 × 3,36 | Plochou dolů, oběma kolíky nahoru |
| [03 · Tělo pouzdra C152](03_Telo_C152.stl) | 58,07 × 60,50 × 15,85 | Rovným dnem dolů, kapsami na magnety nahoru |
| [04 · Zkosený rámeček](04_Ramecek_C152.stl) | 58,07 × 60,50 × 4,70 | Pohledovou stranou se zahloubením pro hlavy šroubů dolů |

### Výchozí nastavení tisku

Pro **PETG** a trysku **0,4 mm** nastav výšku vrstvy **0,20 mm**, pět obvodových stěn a **20% výplň** typu mřížka. Vypni podpěry. V náhledu vrstev zkontroluj hlavně přemostění drážky pro lištu a otvorů v rámečku.

V Bambu Studiu s profilem X1 Carbon a Generic PETG vyšly všechny čtyři díly na jedné podložce v jedné barvě na **39 g a 1 hodinu 33 minut**. Při tisku nadvakrát vyšel adaptér s lištou na 19 g a 48 minut, pouzdro s rámečkem ve dvou barvách na 21 g a 55 minut. Jde o odhady sliceru, čas i spotřeba se mohou lišit.

## Co dokoupit

| Počet | Součást | Kam patří |
| ---: | --- | --- |
| 8 ks | Kotoučový magnet **Ø 10 × 2,3 mm** | 4 do adaptéru ze strany vrtačky, 4 do pouzdra zevnitř. Vestavěné magnety C152 zůstávají na místě. |
| 4 ks | Zatavovací závitová vložka **M2,5**, vnější Ø 3,5 mm, délka 4 mm | Do horní hrany těla pouzdra. Otvory v modelu mají Ø 3,16 mm a hloubku 4,9 mm. |
| 4 ks | Šroub **M2,5 × 6 mm** s válcovou hlavou, délka měřená pod hlavou | Skrz rámeček do vložek. Zahloubení v rámečku má Ø 5,32 mm a hloubku 2,55 mm. |
| 4 ks | Nerezový šroub **3,0 × 30 mm** z Hornbachu | Skrz adaptér místo původních šroubů zadního krytu Makity. Na konkrétní HP001G tato náhrada pasovala. |
| malé množství | Lepidlo vhodné na PETG a povrch magnetů, například dvousložkový epoxid | Na boky magnetů a spodní stranu lišty |

Připrav si také **1× M5Stack StopWatch C152**, páječku s hrotem na zatavovací vložky, nástroje odpovídající hlavám obou sad šroubů a fix na označení polarity.

![Osazení dílů R8. Čtyři magnety v adaptéru, lišta s různými kolíky, čtyři magnety a čtyři mosazné vložky v pouzdře a přišroubovaný rámeček.](../docs/osazeni.jpg)

## Jak držák sestavit

Před prací na vrtačce ji vypni a vyjmi akumulátor podle [návodu Makita HP001G](https://makita.com.sg/wp-content/uploads/2022/04/HP001G_Manual.pdf#page=12). [Malé magnety uchovávej mimo dosah dětí](https://www.cpsc.gov/s3fs-public/5221.pdf). Při lepení a zatavování nech elektroniku mimo pouzdro.

### 1. Vyzkoušej díly nasucho

Odstraň otřepy z dosedacích ploch. Usaď C152 do pouzdra a srovnej USB-C s otvorem v těle. **Výřez na spodní straně rámečku musí navazovat na otvor USB-C.** Šrouby pasují i při otočení rámečku o 180°, ale větší koncovka pak může narazit do jeho hrany.

Zkus zasunout svůj kabel až na doraz a ověř volný chod všech tří tlačítek. V nejtěsnějším místě zbývá v modelu mezi tělem C152 a rámečkem jen asi 0,14 mm. Pokud rámeček nedosedá, zkontroluj polohu modulu a otřepy. Mezeru nestahuj silou šroubů. Kabel odpoj a modul vyjmi.

Vlož lištu do drážky na čele adaptéru a přilož prázdné pouzdro. **Kulatý kolík musí zapadnout do kulatého otvoru, podlouhlý do podlouhlého.** Při opačné orientaci pouzdro nedosedne. Označ si správnou polohu lišty i horní hranu obou dílů.

### 2. Zatav vložky

Čtyři vložky M2,5 zatav kolmo do prázdného těla pouzdra. Horní hrany vložek zarovnej s plochou pod rámečkem. Nech plast vychladnout a ověř, že rámeček dosedá po celém obvodu. Vložky se stejným závitem se liší vnějším průměrem, proto předem porovnej rozměry s tabulkou.

### 3. Zkontroluj polaritu a vlep magnety

Nejdřív vyzkoušej, že magnety dosednou na dno všech osmi kapes. V modelu mají kapsy průměr 10,22 mm v adaptéru a 10,26 mm v pouzdře. Nad magnetem tloušťky 2,3 mm zbývá k přístroji jen asi 0,4 mm. Tloušťka 3 mm by už bránila usazení C152.

1. Přilož každý ze čtyř magnetů pouzdra zvlášť k odpovídajícímu magnetu na zadní straně C152. Označ si plochu, která se přitahuje k přístroji, a pozici magnetu.
2. Usaď je do kapes zevnitř pouzdra, označenou plochou směrem k C152. Na boky dej jen tolik lepidla, aby magnet dosedl na dno. Nech lepidlo vytvrdit.
3. Přilož adaptér k pouzdru podle značek. Ze strany vrtačky postupně vyzkoušej další čtyři magnety. Každý se musí přitahovat ke svému protějšku. Před vyjmutím označ vždy stejnou stranu, například tu, kterou vidíš zvenku.
4. Magnety vlep do adaptéru ve vyzkoušené poloze. Přilep lištu do drážky podle značky. Setři přebytek lepidla z dosedacích ploch a nech spoj vytvrdit podle návodu lepidla.

### 4. Zavři pouzdro a upevni adaptér

Vlož C152 displejem nahoru a nasaď rámeček výřezem k USB-C. Čtyři šrouby **M2,5 × 6 mm** utahuj postupně do kříže. Zkontroluj, že rámeček netlačí na sklo ani tlačítka. Ještě na stole vyzkoušej [první měření](../README.md#první-měření).

Na zadním krytu HP001G nahraď čtyři původní šrouby nerezovými **3,0 × 30 mm** vedenými přes adaptér. Před dotažením ověř závit, délku a průměr hlavy na své vrtačce. Průchozí otvory v adaptéru mají Ø 3,4 mm, zahloubení pro hlavy Ø 6,8 mm. Hlava musí zůstat pod dosedací plochou. Pokud šroub klade nezvyklý odpor nebo se kryt rozevírá, montáž přeruš.

### 5. Zkontroluj opakovatelnost

Na vypnuté vrtačce ověř, že adaptér neblokuje větrací otvory, pouzdro se nekýve a nic netlačí na červené tlačítko. Podepři vrtačku v pevné poloze, po ustálení vynuluj měřidlo tlačítkem **A** a několikrát ho sejmi a nasaď. Mezi pokusy znovu nenuluj. Pokud se údaj mění, zkontroluj dosednutí lišty, otřepy a výšku hlav šroubů.

## Co bylo ověřeno

Sada odpovídá tiskovým projektům R8 pro adaptér s lištou a pro pouzdro se zkoseným rámečkem. Všechny čtyři sítě jsou uzavřené a modely do sebe digitálně zapadají. Lišta v animaci má o 0,8 mm nižší základnu. Použij rozměry z přiloženého STL. Základna lišty je vysoká 1,82 mm a v drážce hluboké 2,02 mm zůstává 0,20 mm pod dosedací plochou.

Přesná shoda se starším fyzickým výtiskem není doložená. Vůli, sílu magnetického spoje a chování při vibracích je potřeba ověřit na konkrétní sestavě.
