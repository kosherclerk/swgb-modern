<div align="center">

[English](README.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [Français](README.fr.md) · **Polski** · [Português (Brasil)](README.pt.md) · [Українська](README.uk.md)

# SWGB Modern

**Graj w Star Wars: Galactic Battlegrounds na współczesnym Windowsie i Linuksie: na szerokim ekranie, w 60 fps, z ostrym tekstem i zoomem.**

[![Release](https://img.shields.io/github/v/release/kosherclerk/swgb-modern)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/kosherclerk/swgb-modern/total)](../../releases)
[![License: MIT](https://img.shields.io/github/license/kosherclerk/swgb-modern)](LICENSE)

[Instalacja](#instalacja) · [Funkcje](#funkcje) · [Wydajność](#wydajność) · [Mody](#mody) · [Pomoc](#pomoc) · [Dokumentacja](#dokumentacja)

<img src="docs/img/enhanced.jpg" alt="Misja z Clone Campaigns na szerokim ekranie z SWGB Modern" width="900">

</div>

<details>
<summary>Zobacz tę samą scenę w oryginalnej grze</summary>
<br>
<img src="docs/img/original.jpg" alt="Ta sama misja w oryginalnej rozdzielczości 800x600" width="900">
</details>

SWGB Modern działa z podstawową wersją gry i z Clone Campaigns, z GOG lub ze Steam. Potrzebujesz własnej kopii gry.

## Instalacja

1. Pobierz `SWGBModern.exe` z [najnowszego wydania](../../releases/latest). Na Linuksie pobierz `SWGBModern-linux-x64` i nadaj mu prawo do uruchamiania (`chmod +x SWGBModern-linux-x64`).
2. Uruchom program. Sam znajdzie grę, ale możesz też wskazać jej folder.
3. Wybierz ustawienia i kliknij **GRAJ**.

Potrzebujesz 64-bitowego Windowsa 10 lub 11 albo 64-bitowego Linuksa. Na Linuksie launcher pomaga [skonfigurować Wine](docs/Linux.md). Mod instaluje się sam, gdy pierwszy raz klikniesz „Graj”. Zawsze uruchamiaj grę z launchera, bo [omija on problemy](docs/HowItWorks.md#game-versions) niektórych wersji. Jeśli masz wersję z GOG i ze Steam, wybierz jedną na liście *Folder gry*. Każda ma własne ustawienia.

Mod tylko dodaje pliki i nigdy nie zmienia plików gry. Jeśli używasz już innego `ddraw.dll` lub `dsound.dll`, mod zachowa jego kopię. Aby usunąć mod, kliknij w launcherze *Odinstaluj*.

<details>
<summary>Zobacz launcher</summary>
<br>
<img src="docs/img/launcher.png" alt="Karta „Ekran” w launcherze (po angielsku)" width="700">
</details>

## Funkcje

| | Oryginalna gra na współczesnym Windowsie | Z SWGB Modern |
|---|---|---|
| **Obraz** | Tylko 4:3, do 1280×1024 | Szeroki ekran, bez ramki lub w oknie |
| **Klatki na sekundę** | 10–20 fps | Do 60 fps przy tej samej szybkości gry |
| **Użycie procesora** | Jeden rdzeń stale na 100% | Prawie zero w menu, kilka procent w bitwie |
| **Suwaki głośności** | Zmieniają głośność Windowsa | Zmieniają tylko głośność gry |
| **Alt+Tab** | Złe kolory i awarie | Działa i może wstrzymać grę |

### Grafika
- **Prawdziwy szeroki ekran** z panelem poleceń przebudowanym tak, by pasował do szerszego obrazu.
- **Tekst HD** rysowany na nowo w rozdzielczości twojego ekranu.
- **Gładka mgła wojny** zamiast oryginalnej szachownicy.
- **Zoom** od 200% do 60%, kółkiem myszy lub klawiaturą. Interfejs zachowuje swój rozmiar.
- **Duży interfejs w 1440p i 4K.** Powiększ sam panel i zachowaj szeroki widok mapy.
- **Płynne przewijanie** w 60 fps, a na szybszych monitorach nawet w 165 fps.
- **Pięć filtrów powiększania**, od ostrych pikseli po gładki obraz. Mod wybiera najlepszy dla twojego ekranu.
- **Sześć rendererów:** Direct3D 10.1, 11 i 12, Vulkan, OpenGL oraz programowy. Jeśli jeden nie działa na twoim komputerze, mod przełącza się na inny.

<img src="docs/img/detail.jpg" alt="Po lewej: oryginalny tekst i mgła w szachownicę. Po prawej: tekst HD i gładka mgła" width="800">

<details>
<summary>Zobacz oddalony widok gry</summary>
<br>
<img src="docs/img/zoom.jpg" alt="Ta sama misja w oddaleniu, z panelem w normalnym rozmiarze" width="900">
</details>

Wolisz oryginalny wygląd? Wybierz profil *Wierny*, aby mieć tylko poprawki zgodności, albo *Ulepszony*, aby włączyć ulepszenia obrazu. Każdą opcję możesz też zmienić osobno.

Chcesz zostawić grę lub Expanding Fronts dokładnie takie, jakie są, ale z lepszym obrazem? Wybierz na karcie „Gra” opcję *Tylko obraz*. Mod będzie wtedy tylko wyświetlał grę na ekranie. Możesz to wybrać osobno dla każdej wersji.

### Dźwięk i wygoda
- Nowy silnik dźwięku o lepszej jakości. Zawsze używa domyślnego urządzenia audio Windowsa.
- Podczas gry mysz nie wychodzi poza grę, ale w menu i w czasie pauzy porusza się swobodnie.
- Filmy wprowadzające znowu działają. Jeśli w Windowsie brakuje starego kodeka, launcher może je przekonwertować.
- Automatyczny zapis w grze jednoosobowej i kopie, gdy nadpisujesz istniejący zapis.
- Launcher po polsku, angielsku, francusku, hiszpańsku, niemiecku, portugalsku i ukraińsku.
- Edytor skrótów klawiszowych w launcherze.
- Sprawdzanie gry wieloosobowej, które znajduje różnice w plikach, zanim gra straci przez nie synchronizację.
- Wybierz, jak dużą część mapy widzisz, taką samą na każdym ekranie. W grze wieloosobowej możesz dać wszystkim ten sam widok, żeby większy monitor nie dawał przewagi.
- Szybsze rozkazy w grze wieloosobowej: jednostki reagują po około 0,1 sekundy zamiast 0,4.
- Opcjonalny tryb 4 GB pamięci.
- Wbudowany menedżer modów, który obsługuje też Expanding Fronts.

### Stabilność
- Jeśli sterownik graficzny ciągle powoduje awarie gry, mod przełącza się na inny renderer.
- Gra jest zmieniana tylko w pamięci. Gracze z modem i bez niego mogą grać razem.
- Poprawki dwóch błędów, przez które gry sieciowe mogły stracić synchronizację: jednego związanego z Gunganami i jednego w Expanding Fronts.
- Poprawka awarii Expanding Fronts, gdy inny gracz dołącza do twojej gry.
- Zrzuty pamięci po awarii zostają na twoim komputerze. Nic nie jest wysyłane.

## Wydajność

Ta sama misja w 4K w porównaniu z [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) 7.1, popularną nakładką na stare gry DirectDraw. Użycie procesora dotyczy jednego rdzenia.

| | Procesor w menu | Procesor w bitwie | Procesor przy przewijaniu | Karta graficzna | FPS przy przewijaniu |
|---|---:|---:|---:|---:|---:|
| cnc-ddraw | 100% | 99% | 98% | 2% | 9 |
| cnc-ddraw z ogranicznikiem szybkości gry | 99% | 35% | 34% | 2% | 15 |
| **SWGB Modern**, oryginalny wygląd | **3%** | **6%** | **6%** | 1% | 16 |
| **SWGB Modern**, szeroki ekran w 60 fps | **2%** | **9%** | **17%** | 2% | **53** |
| **SWGB Modern**, wszystkie ulepszenia | **1%** | **12%** | **21%** | 3% | **52** |

cnc-ddraw obsługuje setki gier i działa też na macOS oraz starszych wersjach Windowsa. SWGB Modern obsługuje tylko tę jedną grę, dlatego może dodać rzeczy, których ogólna nakładka nie potrafi. Zobacz [pełne porównanie](docs/Comparison.md) albo [opis testów](docs/Performance.md).

## Mody

Aby dodać mod, otwórz kartę **Mody**, kliknij *Dodaj mod...* i wybierz folder z jego plikami. Jeśli mod jest w archiwum, najpierw je rozpakuj. Mod pojawi się potem na liście wersji, które możesz uruchomić.

Każdy mod dostaje własną pełną kopię gry z osobnymi zapisami, więc nie może zepsuć oryginalnej gry ani innych modów. Kopia zajmuje około 0,8 GB plus rozmiar moda. Gdy usuniesz mod, jego kopia trafi do Kosza.

Launcher ostrzega, jeśli mod zawiera uszkodzone pliki albo pliki zrobione do Age of Empires II.

**Gra wieloosobowa:** wszyscy muszą mieć ten sam *kod zasad*, widoczny na karcie „Mody”. To suma kontrolna danych jednostek, SI i map. Jeśli kody się różnią, gra straci synchronizację.

Expanding Fronts ma [własną stronę](docs/ExpandingFronts.md).

## Pomoc

- **Gra się nie uruchamia.** Spróbuj ponownie. Po dwóch awariach z rzędu mod przełącza się na inny renderer. Możesz też wybrać go samodzielnie na karcie „Ekran”.
- **Mod się nie instaluje.** Jeśli gra jest w `Program Files`, uruchom launcher raz jako administrator.
- **Gry przez LAN lub IP nie działają.** Włącz DirectPlay na karcie „Poprawki”.
- **Coś innego jest nie tak.** Włącz *diagnostykę* na karcie „Aktualizacje” i naciśnij **Ctrl+Shift+F12**, gdy problem wystąpi. Potem dołącz nagranie do [zgłoszenia na GitHubie](../../issues).

Więcej znajdziesz w [Troubleshooting](docs/Troubleshooting.md) (po angielsku).

**Skróty:** Alt+Enter przełącza między pełnym ekranem a oknem. Kółko myszy albo Ctrl+Plus i Ctrl+Minus zmieniają zoom, jeśli jest włączony, a Ctrl+Backspace wraca do 100%. Dowolny klawisz pomija film wprowadzający, a Esc pomija wszystkie.

## Dokumentacja

Te strony są dostępne tylko po angielsku.

| | |
|---|---|
| [Troubleshooting](docs/Troubleshooting.md) | Częste problemy i zgłaszanie błędów |
| [Settings](docs/Settings.md) | Wszystkie opcje w `SWGBModern.ini` |
| [Comparison](docs/Comparison.md) | Porównanie moda z cnc-ddraw, dgVoodoo2 i DDrawCompat |
| [Performance](docs/Performance.md) | Pomiary i jak je wykonać |
| [Expanding Fronts](docs/ExpandingFronts.md) | Używanie moda z Expanding Fronts |
| [Linux](docs/Linux.md) | Konfiguracja, z poleceniami dla poszczególnych dystrybucji |
| [How the mod works](docs/HowItWorks.md) | Każda funkcja i sposób, w jaki działa |
| [How multiplayer works](docs/Multiplayer.md) | Szybsze rozkazy, zgubione wiadomości, ta sama kamera dla wszystkich i utrata synchronizacji |
| [How the original game works](docs/GameEngine.md) | Czego dowiedzieliśmy się o silniku: ekrany, czas, gra wieloosobowa i błędy |
| [Rendering](docs/Rendering.md) | Jak klatka trafia z gry na ekran |
| [Color pipeline](docs/ColorPipeline.md) | Formaty obrazów, palety i funkcje rysujące gry |
| [Building and testing](docs/Development.md) | Dla programistów |
| [Contributing](CONTRIBUTING.md) | Jak pomóc w projekcie |
| [Security policy](SECURITY.md) | Jak poufnie zgłosić problem z bezpieczeństwem |

## Licencja

MIT, zobacz [LICENSE](LICENSE). SWGB Modern nie jest powiązany z Lucasfilm, LucasArts, Disney, Ensemble Studios ani GOG. Nie zawiera żadnych plików gry.
