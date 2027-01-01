<div align="center">

[English](README.md) · **Deutsch** · [Español](README.es.md) · [Français](README.fr.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt.md) · [Українська](README.uk.md)

# SWGB Modern

**Star Wars: Galactic Battlegrounds auf aktuellem Windows und Linux spielen – mit Breitbild, 60 fps, scharfem Text und Zoom.**

[![Release](https://img.shields.io/github/v/release/kosherclerk/swgb-modern)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/kosherclerk/swgb-modern/total)](../../releases)
[![License: MIT](https://img.shields.io/github/license/kosherclerk/swgb-modern)](LICENSE)

[Installation](#installation) · [Funktionen](#funktionen) · [Leistung](#leistung) · [Mods](#mods) · [Hilfe](#hilfe) · [Dokumentation](#dokumentation)

<img src="docs/img/enhanced.jpg" alt="Eine Mission aus Clone Campaigns im Breitbild mit SWGB Modern" width="900">

</div>

<details>
<summary>Dieselbe Szene im Originalspiel ansehen</summary>
<br>
<img src="docs/img/original.jpg" alt="Dieselbe Mission in der ursprünglichen Auflösung von 800x600" width="900">
</details>

SWGB Modern funktioniert mit dem Grundspiel und mit Clone Campaigns, von GOG oder Steam. Du brauchst dein eigenes Exemplar des Spiels.

## Installation

1. Lade `SWGBModern.exe` aus der [neuesten Version](../../releases/latest) herunter. Unter Linux lädst du `SWGBModern-linux-x64` herunter und machst die Datei ausführbar (`chmod +x SWGBModern-linux-x64`).
2. Starte das Programm. Es findet dein Spiel automatisch. Du kannst den Ordner auch selbst auswählen.
3. Wähle deine Einstellungen und klicke auf **SPIELEN**.

Du brauchst Windows 10 oder 11 mit 64 Bit oder ein 64-Bit-Linux. Unter Linux hilft dir der Launcher, [Wine einzurichten](docs/Linux.md). Die Mod installiert sich selbst, wenn du zum ersten Mal auf „Spielen“ klickst. Starte das Spiel immer über den Launcher, denn er [umgeht Probleme](docs/HowItWorks.md#game-versions) mancher Versionen. Wenn du die GOG- und die Steam-Version hast, wähle eine in der Liste *Spielordner* aus. Jede behält ihre eigenen Einstellungen.

Die Mod fügt nur Dateien hinzu und ändert nie die des Spiels. Falls du schon eine andere `ddraw.dll` oder `dsound.dll` verwendest, wird sie als Sicherung aufbewahrt. Um die Mod zu entfernen, klicke im Launcher auf *Deinstallieren*.

<details>
<summary>Den Launcher ansehen</summary>
<br>
<img src="docs/img/launcher.png" alt="Der Tab „Anzeige“ des Launchers (auf Englisch)" width="700">
</details>

## Funktionen

| | Originalspiel auf aktuellem Windows | Mit SWGB Modern |
|---|---|---|
| **Bild** | Nur 4:3, bis 1280×1024 | Breitbild, randlos oder im Fenster |
| **Bildrate** | 10–20 fps | Bis 60 fps bei gleicher Spielgeschwindigkeit |
| **Prozessorlast** | Ein Kern immer bei 100 % | Fast null in Menüs, wenige Prozent in der Schlacht |
| **Lautstärkeregler** | Ändern die Lautstärke von Windows | Ändern nur die Lautstärke des Spiels |
| **Alt+Tab** | Falsche Farben und Abstürze | Funktioniert und kann das Spiel anhalten |

### Grafik
- **Echtes Breitbild** mit einer neu aufgebauten Befehlsleiste, die zum breiteren Bild passt.
- **HD-Text**, der in der Auflösung deines Bildschirms neu gezeichnet wird.
- **Weicher Kriegsnebel** statt des ursprünglichen Schachbrettmusters.
- **Zoom** von 200 % bis 60 %, mit dem Mausrad oder der Tastatur. Die Bedienoberfläche bleibt gleich groß.
- **Große Bedienoberfläche bei 1440p und 4K.** Vergrößere nur die Leiste und behalte die weite Sicht auf die Karte.
- **Flüssiges Scrollen** mit 60 fps, auf schnelleren Monitoren mit bis zu 165 fps.
- **Fünf Filter zum Vergrößern**, von pixelgenau bis glatt. Die Mod wählt den besten für deinen Bildschirm.
- **Sechs Renderer:** Direct3D 10.1, 11 und 12, Vulkan, OpenGL und Software. Wenn einer auf deinem PC nicht funktioniert, wechselt die Mod zu einem anderen.

<img src="docs/img/detail.jpg" alt="Links: ursprünglicher Text und Nebel im Schachbrettmuster. Rechts: HD-Text und weicher Nebel" width="800">

<details>
<summary>Das herausgezoomte Spiel ansehen</summary>
<br>
<img src="docs/img/zoom.jpg" alt="Dieselbe Mission herausgezoomt, mit der Leiste in normaler Größe" width="900">
</details>

Dir gefällt das ursprüngliche Aussehen besser? Mit dem Profil *Originalgetreu* bekommst du nur die Korrekturen für die Kompatibilität, mit *Verbessert* auch die Verbesserungen am Bild. Du kannst jede Option einzeln ändern.

Du möchtest das Spiel oder Expanding Fronts genau so lassen, wie es ist, nur mit besserem Bild? Wähle im Tab „Spielen“ *Nur das Bild*. Die Mod bringt das Spiel dann nur auf deinen Bildschirm. Das kannst du für jede Version einzeln festlegen.

### Ton und Komfort
- Neue Audio-Engine mit besserem Klang. Sie verwendet immer das Standard-Audiogerät von Windows.
- Die Maus bleibt im Spiel, in Schlachten und in Menüs. Alt+Tab oder die Windows-Taste gibt sie frei.
- Die Introvideos funktionieren wieder. Falls in Windows der alte Codec fehlt, kann der Launcher sie für dich umwandeln.
- Automatisches Speichern im Einzelspielermodus und Sicherungen, wenn du einen Spielstand überschreibst.
- Launcher auf Deutsch, Englisch, Französisch, Polnisch, Portugiesisch, Spanisch und Ukrainisch.
- Editor für Tastenkürzel im Launcher.
- Mehrspielerprüfung, die unterschiedliche Spieldateien findet, bevor das Spiel deswegen die Synchronisation verliert.
- Du bestimmst, wie viel von der Karte du siehst, auf jedem Bildschirm gleich viel. Im Mehrspielermodus kannst du allen Spielern dieselbe Sicht geben, damit ein größerer Monitor kein Vorteil ist.
- Schnellere Befehle im Mehrspielermodus: Einheiten reagieren nach etwa 0,1 statt 0,4 Sekunden.
- Auf Wunsch kann das Spiel bis zu 4 GB Arbeitsspeicher nutzen.
- Eingebaute Verwaltung für Mods, auch für Expanding Fronts.

### Stabilität
- Wenn ein Grafiktreiber das Spiel immer wieder abstürzen lässt, wechselt die Mod zu einem anderen Renderer.
- Das Spiel wird nur im Arbeitsspeicher verändert. Spieler mit und ohne die Mod können zusammen spielen.
- Korrekturen für zwei Fehler, durch die Netzwerkspiele die Synchronisation verlieren konnten: einer bei den Gunganern und einer in Expanding Fronts.
- Korrektur eines Absturzes in Expanding Fronts, wenn ein anderer Spieler deinem Spiel beitritt.
- Absturzabbilder bleiben auf deinem PC. Es wird nichts hochgeladen.

## Leistung

Dieselbe Mission in 4K, verglichen mit [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) 7.1, einem beliebten Wrapper für alte DirectDraw-Spiele. Die Prozessorlast gilt für einen einzelnen Kern.

| | Prozessor in Menüs | Prozessor in der Schlacht | Prozessor beim Scrollen | Grafikkarte | FPS beim Scrollen |
|---|---:|---:|---:|---:|---:|
| cnc-ddraw | 100 % | 99 % | 98 % | 2 % | 9 |
| cnc-ddraw mit begrenzter Spielgeschwindigkeit | 99 % | 35 % | 34 % | 2 % | 15 |
| **SWGB Modern**, ursprüngliches Aussehen | **3 %** | **6 %** | **6 %** | 1 % | 16 |
| **SWGB Modern**, Breitbild mit 60 fps | **2 %** | **9 %** | **17 %** | 2 % | **53** |
| **SWGB Modern**, alle Verbesserungen | **1 %** | **12 %** | **21 %** | 3 % | **52** |

cnc-ddraw unterstützt Hunderte von Spielen und läuft auch auf macOS und älteren Windows-Versionen. SWGB Modern unterstützt nur dieses eine Spiel und kann deshalb Dinge, die einem allgemeinen Wrapper nicht möglich sind. Mehr dazu im [ausführlichen Vergleich](docs/Comparison.md) und in der Beschreibung der [Messungen](docs/Performance.md).

## Mods

Um eine Mod hinzuzufügen, öffne den Tab **Mods**, klicke auf *Mod hinzufügen...* und wähle den Ordner mit ihren Dateien. Wenn die Mod als Archiv kommt, entpacke sie zuerst. Danach steht sie in der Liste der Versionen, die du starten kannst.

Jede Mod bekommt eine eigene vollständige Kopie des Spiels mit getrennten Spielständen. So kann sie weder deinem Originalspiel noch anderen Mods schaden. Eine Kopie braucht etwa 0,8 GB und dazu den Platz für die Mod. Wenn du eine Mod entfernst, kommt ihre Kopie in den Papierkorb.

Der Launcher warnt dich, wenn eine Mod beschädigte Dateien enthält oder Dateien, die für Age of Empires II gemacht sind.

**Mehrspielermodus:** Alle brauchen denselben *Regelcode*. Er steht im Tab „Mods“ und ist eine Prüfsumme über die Daten von Einheiten, KI und Karten. Wenn die Codes verschieden sind, verliert das Spiel die Synchronisation.

Zu Expanding Fronts gibt es [eine eigene Seite](docs/ExpandingFronts.md).

## Hilfe

- **Das Spiel startet nicht.** Versuche es noch einmal. Nach zwei Abstürzen hintereinander wechselt die Mod zu einem anderen Renderer. Du kannst im Tab „Anzeige“ auch selbst einen auswählen.
- **Die Mod lässt sich nicht installieren.** Wenn das Spiel in `Program Files` liegt, starte den Launcher einmal als Administrator.
- **LAN- oder IP-Spiele funktionieren nicht.** Schalte DirectPlay im Tab „Korrekturen“ ein.
- **Etwas anderes stimmt nicht.** Schalte im Tab „Updates“ die *Diagnose* ein und drücke **Strg+Umschalt+F12**, wenn das Problem auftritt. Hänge die Aufnahme dann an ein [Issue auf GitHub](../../issues) an.

Mehr dazu unter [Troubleshooting](docs/Troubleshooting.md) (auf Englisch).

**Tastenkürzel:** Alt+Enter wechselt zwischen Vollbild und Fenster. Das Mausrad oder Strg+Plus und Strg+Minus zoomen, wenn der Zoom eingeschaltet ist, und Strg+Rücktaste geht zurück auf 100 %. Jede Taste überspringt ein Introvideo, Esc überspringt alle.

## Dokumentation

Diese Seiten gibt es nur auf Englisch.

| | |
|---|---|
| [Troubleshooting](docs/Troubleshooting.md) | Häufige Probleme und wie du einen Fehler meldest |
| [Settings](docs/Settings.md) | Alle Optionen in `SWGBModern.ini` |
| [Comparison](docs/Comparison.md) | Die Mod im Vergleich mit cnc-ddraw, dgVoodoo2 und DDrawCompat |
| [Performance](docs/Performance.md) | Messungen und wie du sie selbst machst |
| [Expanding Fronts](docs/ExpandingFronts.md) | Die Mod zusammen mit Expanding Fronts verwenden |
| [Linux](docs/Linux.md) | Einrichtung, mit den Befehlen für die einzelnen Distributionen |
| [How the mod works](docs/HowItWorks.md) | Jede Funktion und wie sie gemacht ist |
| [How multiplayer works](docs/Multiplayer.md) | Schnellere Befehle, verlorene Nachrichten, dieselbe Kamera für alle und Spiele ohne Synchronisation |
| [How the original game works](docs/GameEngine.md) | Was wir über die Engine herausgefunden haben: Bildschirme, Timing, Mehrspielermodus und Fehler |
| [Rendering](docs/Rendering.md) | Wie ein Bild vom Spiel auf deinen Bildschirm kommt |
| [Color pipeline](docs/ColorPipeline.md) | Bildformate, Paletten und Zeichenfunktionen des Spiels |
| [Building and testing](docs/Development.md) | Für Entwickler |
| [Contributing](CONTRIBUTING.md) | Wie du beim Projekt helfen kannst |
| [Security policy](SECURITY.md) | Wie du ein Sicherheitsproblem vertraulich meldest |

## Lizenz

MIT, siehe [LICENSE](LICENSE). SWGB Modern steht in keiner Verbindung zu Lucasfilm, LucasArts, Disney, Ensemble Studios oder GOG. Es enthält keine Dateien des Spiels.
