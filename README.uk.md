# Linux для HP Jornada 680/690

[English](README.md) | Українська

Сучасне ядро Linux (7.3) і невелика система на BusyBox та musl для кишенькових
комп'ютерів HP Jornada 680 і 690 (процесор Hitachi SH7709A, архітектура SuperH SH3).
Linux запускається з-під Windows CE завантажувачем `hpcboot` і працює з CF-картки.
Windows CE у ПЗП лишається недоторканою: повернення до неї — кнопка Reset. Але Linux займає
всю ОЗП, тож дані, які Windows CE тримає в пам'яті (файли, налаштування), при цьому втрачаються.

Проєкт натхненний [e1z0/jornada-linux](https://github.com/e1z0/jornada-linux) (Jornada 720, ARM),
але для 6xx усе інше: інший процесор, інше ядро, інший завантажувач.

![HP Jornada 690 з Wi-Fi картою Cisco під Linux 7.3, на екрані прогноз погоди](docs/images/jornada690-wifi.jpg)

*Jornada 690 з погодою, отриманою по Wi-Fi через карту Cisco Aironet 350. Нижче: інтернет-радіо, htop і Midnight Commander.*

<p>
  <img src="docs/images/radio.png" width="98.5%" alt="Інтернет-радіо на консолі Jornada">
  <img src="docs/images/htop.png" width="49%" alt="htop на консолі Jornada">
  <img src="docs/images/mc.png" width="49%" alt="Midnight Commander на консолі Jornada">
</p>

## Що працює

| Що | 690 | Примітки |
|---|---|---|
| Завантаження через hpcboot | ✅ | `hpcboot-sh3.exe` з NetBSD 10.1; на 680 — нестиснене ядро |
| Налаштування в меню | ✅ | `jornada-config`, також на значку біля екрана ([користування](docs/uk/usage.md#налаштування)) |
| Автозапуск | ✅ | `autostart on`: після Reset одразу в Linux, без жодного дотику ([як](docs/uk/install.md#автозапуск)) |
| Пам'ять | ✅ | 690: 32 МБ з `0x0d000000`; 680: 16 МБ з `0x0c000000` ([hardware](docs/uk/hardware.md#память)) |
| Екран 640×240, консоль | ✅ | `hitfb`, 16 біт, текстова консоль 80×30 |
| Клавіатура | ✅ | розкладку виправлено патчем; українська на Alt + Shift ([користування](docs/uk/usage.md#українська-розкладка)); Fn дає надруковані символи <code>~ &#96; { } [ ]</code>, PgUp/PgDn/Home/End, яскравість, гучність і знімки екрана ([користування](docs/uk/usage.md#клавіша-fn-і-яскравість)) |
| Тачскрін | ✅ | може бути мишею в налаштуваннях, `mc`, `htop` і радіо ([користування](docs/uk/usage.md#сенсорний-екран)); працюють і [значки поруч](docs/uk/usage.md#значки-біля-екрана) |
| CF-картка | ✅ | `pata_platform`, коренева система — `rootfs.img` на ній |
| Послідовний порт | ✅ | 115200 8N1, консоль і вхід |
| Годинник (RTC) | ✅ | виправлено патчем; без батарейки CR2032 час береться з мережі |
| PCMCIA, мережа | ✅ | D-Link DE-660CT (NE2000, `pcnet_cs`); DHCP або статична адреса |
| Wi-Fi | ✅ | Cisco Aironet 350 (`airo_cs`), лише відкриті мережі та WEP, без WPA ([usage](docs/uk/usage.md#wi-fi)) |
| SSH, SFTP | ✅ | dropbear (лише ключі) + `sftp-server` з OpenSSH |
| Програми | ✅ | mc, nano, htop, wavplay, BusyBox |
| Менеджер пакетів | ✅ | `opkg` встановлює й оновлює програми з [jornada6xx-packages](https://github.com/aisaiev/jornada6xx-packages) ([usage](docs/uk/usage.md#встановлення-й-оновлення-програм)) |
| Інтернет-радіо | ✅ | `radio`: станції MP3 через http і https, довідник Radio Browser ([usage](docs/uk/usage.md#інтернет-радіо)) |
| Батарея | ✅ | `apm` показує мережу чи батарею, заряджання і відсотки (з напруги, тож приблизні); час роботи невідомий |
| Звук | ✅ | 8-бітний ЦАП, 8–44 кГц, гучність на Fn + `,` і `.`, `wavplay` ([hardware](docs/uk/hardware.md#звук)) |
| Кнопка on/off | ✅ | гасить і вмикає екран з підсвіткою (`/etc/acpi/power`) |
| Сон / suspend | ❌ | зависає під час приспання пристроїв ([hardware](docs/uk/hardware.md#сон)) |
| IrDA | ❓ | ще не перевірявся |
| Jornada 680 | ✅ | завантаження, дротова мережа, Wi-Fi, SSH, звук, кнопка on/off, Fn, яскравість і контраст, значки біля екрана, батарея, перезапуск, порт, memtest; програмам ~11 МБ |

## Швидкий старт

1. Візьміть CF-картку на 512 МБ – 2 ГБ і відформатуйте її у **FAT16** (Windows CE 2.11 не читає FAT32).
   На більшій картці потрібен розділ до 2 ГБ, див. [встановлення](docs/uk/install.md#картка).
2. Завантажте `jornada6xx-linux-…-card.zip` з [Releases](https://github.com/aisaiev/jornada6xx-linux/releases) і розпакуйте в корінь картки
   або зберіть усе самі (`./build.sh`, див. [збирання](docs/uk/building.md)) і скопіюйте `out/card/`.
3. За бажанням покладіть поруч `jornada.cfg` (адреса в мережі) і `authorized_keys` (ключі SSH).
4. На Jornada запустіть `hpcboot-sh3.exe`, виберіть ядро `jornada690.elf` (на 680 — `jornada680.elf`),
   платформу **HP Jornada 690** (або 680), натисніть **Boot**, потім **Yes**.

Детальніше: [встановлення і запуск](docs/uk/install.md), [користування](docs/uk/usage.md).

## Документація

- [Встановлення і запуск](docs/uk/install.md)
- [Користування: вхід, мережа, програми](docs/uk/usage.md)
- [Залізо: пам'ять, порти, що й як працює](docs/uk/hardware.md)
- [Збирання з вихідних кодів](docs/uk/building.md)
- [Патчі ядра](docs/uk/kernel-patches.md)
- [Налагодження](docs/uk/debugging.md)

## Як це влаштовано

```
Windows CE ── hpcboot-sh3.exe ── jornada690.elf (ядро + вшитий initramfs)
                                      │  /init: монтує CF, підключає rootfs.img (loop, ext4)
                                      ▼
                                 rootfs.img: BusyBox, musl, mc, nano, htop, dropbear …
                                      │  налаштування з CF: jornada.cfg, authorized_keys
```

## Подяки

- [OpenADK](https://openadk.org) (Waldemar Brodkorb) — перший робочий Linux на 690 у 2025 році,
  звідти ж правильна адреса пам'яті.
- Artur Rojek — драйвер слота PCMCIA на HD6446x (`kernel/patches/0004-*`).
- Benjamin Reed, Javier Achirica, Jean Tourrilhes та інші автори `airo` — драйвер Wi-Fi карт
  Cisco Aironet (`kernel/patches/0008-*`).
- NetBSD/hpcsh — завантажувач `hpcboot`.
- Kristoffer Ericson та JLime — старі гілки `linux-hpc` і завантажувач `shlo`.

## Ліцензія

[GPL-2.0-only](LICENSE), як і саме ядро Linux. Патч `0004` — автор Artur Rojek, теж GPL-2.0.
Програми, які збираються в образ (BusyBox, musl, mc, dropbear тощо), мають власні ліцензії.

## Торгові марки

Це аматорський проєкт. Він не пов'язаний із HP, Microsoft чи іншими згаданими тут компаніями, і вони його не підтримують.
HP, Jornada, Windows та інші назви — торгові марки їхніх власників.
