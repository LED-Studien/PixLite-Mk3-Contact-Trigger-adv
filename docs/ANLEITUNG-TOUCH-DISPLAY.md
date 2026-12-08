# Kurzanleitung: Touch-Display (Waveshare ESP32-S3-Touch-LCD-3.5 und 3.5B)

Gilt für Firmware **1.1.1**. Das Display ist das Bedienteil im Alltag: Szenen
starten, umschalten, Helligkeit regeln und den Zustand ablesen. Eingerichtet
wird alles über die **Web-Oberfläche**.

## 1. Firmware aufspielen

**Voraussetzungen**

- Arduino IDE 2 mit dem Boardpaket **esp32 von Espressif, Version 3.3.10 oder neuer**
- Bibliothek **LovyanGFX** (Bibliotheksverwalter, getestet mit 1.3.0)
- nur für das **3.5B**: zusätzlich Bibliothek **GFX Library for Arduino**
  (Bibliotheksverwalter, getestet mit 1.7.0)

**Welches Board?** Waveshare verkauft zwei verschiedene Boards mit 3,5-Zoll-Display.
Die Bezeichnung steht auf der Platine:

| Aufdruck | Sketch-Ordner |
|---|---|
| ESP32-S3-Touch-LCD-3.5 | `generated/AdvatekTrigger-Waveshare-ESP32-S3-Touch-LCD-3.5/` |
| ESP32-S3-Touch-LCD-3.5B oder 3.5B-C | `generated/AdvatekTrigger-Waveshare-ESP32-S3-Touch-LCD-3.5B/` |

Der falsche Sketch läuft zwar, das Display zeigt dann aber nur bunte Pixel
und der Touch reagiert nicht.

**Sketch:** den passenden Ordner öffnen. Er enthält neben dem Sketch die Datei
`partitions.csv`. Diese muss im Ordner bleiben, sie legt den Speicher für die
Konfiguration an.

**Einstellungen unter „Werkzeuge“**

| Option | Wert |
|---|---|
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | Huge APP (wird durch `partitions.csv` ersetzt) |
| PSRAM | OPI PSRAM |
| USB Mode | Hardware CDC and JTAG |
| USB CDC On Boot | Enabled |

Hochladen. Falls der Upload keine Verbindung bekommt: **BOOT** gedrückt
halten, kurz **RST** drücken, BOOT loslassen und erneut hochladen.

## 2. Erste Einrichtung

1. Nach dem Start zeigt das Display oben eine orange Zeile
   **„AP Advatek-Trigger-XXXXXX 192.168.4.1“**. Mit diesem WLAN verbinden
   (Handy oder Laptop) und **http://192.168.4.1/** öffnen.
2. **Network → Advanced → Operational Wi-Fi:** SSID und Passwort eintragen.
   - Nur **2,4 GHz**-Netze, das ESP32-S3 kann kein 5 GHz.
   - Die SSID muss **exakt** geschrieben sein, auch Groß-/Kleinschreibung.
3. **Addressing:** in der Regel *Automatic (DHCP)*. Die IP-Felder erscheinen
   nur bei *Static IPv4* und gelten dann für das WLAN, nicht für den Zugangspunkt.
4. **Save network and restart** zweimal antippen. Die Seite zeigt danach, in
   welches Netz das Gerät wechselt. Das eigene Gerät wieder mit diesem Netz
   verbinden und **http://advatrigger.local/** (oder die IP aus der
   Display-Kopfzeile) öffnen.
5. **PixLite Mk3 hinzufügen:** im Abschnitt PixLite suchen bzw. eintragen.
   Ohne PixLite lassen sich keine Aktionen speichern.

## 3. Eingänge konfigurieren

Es gibt **12 Eingänge**. Jeder aktivierte Eingang erscheint auf dem Display
als Taste. Verdrahtet werden können nur **GPIO 43 und 44** (Stiftleiste, Kontakt
gegen GND). Alle anderen Eingänge sind reine Display-Tasten:

- **GPIO pin → „Display button only“:** nur über das Display bedienbar.
- **GPIO 43/44:** verdrahteter Kontakt **und** Display-Taste zugleich.

**Name:** erscheint auf der Taste. Lange Namen laufen als Lauftext durch.

**On-Aktion:** bestimmt, wie sich die Taste auf dem Display verhält:

| On-Aktion | Verhalten auf dem Display |
|---|---|
| Play scene, Play playlist, Live mode (stop playback), Blank outputs, Test mode (Farbe / Farbverlauf) | **Auswahl:** immer nur eine aktiv (orange). Ein Tipp wählt aus, ein zweiter Tipp wählt ab. |
| Next scene, Previous scene, Release override, keine Aktion | **Taster:** ein Tipp löst einmal aus, die Auswahl bleibt bestehen. |
| Intensity brighter / darker | **Halten:** regelt, solange der Finger auf der Taste liegt. |
| Set intensity | **Schieberegler** 0–100 % über die volle Breite. |

**Off-Aktion:** wird ausgeführt, wenn eine Auswahl-Taste abgewählt wird oder
eine andere Taste der Gruppe übernimmt. Die Off-Aktion der alten Taste kommt
dabei immer **vor** der On-Aktion der neuen. Für Szenen bleibt sie meist leer.

**Contact type (Momentary/Maintained), Normally closed, Debounce:** gelten für
**verdrahtete** Kontakte. Auf dem Display zählt nur die On-Aktion.

**Typische Belegung:** einige Szenen-Tasten, dazu je eine Taste *Live* und
*Blank* (alle in der Auswahlgruppe), *Next* und *Previous* als Taster, *heller*
und *dunkler* zum Halten und ein Regler mit *Set intensity*.

## 4. Aufbau des Displays

```
┌───────────────────────────────────────────────────────┬──────────┐
│ ▂▄▆█ QH01          Szene 3           172.16.33.217    │          │  Kopfzeile
│ AP Advatek-Trigger-8FCBA4            192.168.4.1      │          │  (nur bei aktivem AP)
├───────────────────────────────────────────────────────┤ Control  │
│ ┌──────────────────┐  ┌──────────────────┐            │          │
│ │     Szene 1      │  │     Szene 2      │            ├──────────┤
│ │  Select: Szene 1 │  │  Select: Szene 2 │            │  Status  │
│ └──────────────────┘  └──────────────────┘            │          │
│ ┌────────────────────────────────────────┐            ├──────────┤
│ │ Helligkeit                        75 % │            │  Inputs  │
│ │ ━━━━━━━━━━━━━━━━━━━━━━━━━━━●───────     │            │          │
│ └────────────────────────────────────────┘            │          │
└───────────────────────────────────────────────────────┴──────────┘
```

**Kopfzeile**

- **Links:** WLAN-Empfang (4 Balken) und Netzname. Ein **roter Punkt** heißt:
  nicht verbunden.
- **Mitte (orange):** was der PixLite gerade ausgibt, so wie er es selbst
  meldet: Szenen- bzw. Playlist-Name, *Blank*, *Live* oder *PixLite offline*.
  Das gilt auch, wenn am Controller selbst umgeschaltet wurde.
- **Rechts:** IP-Adresse des Geräts bzw. „connecting…“.

**Orange Zeile darunter:** Der Einrichtungs- bzw. Recovery-Zugangspunkt ist
aktiv, mit Name und IP.

**Menü rechts:** drei feste Tasten für die Seiten *Control* (Standard),
*Status* und *Inputs*.

## 5. Bedienung

**Seite Control**

- **Auswahl-Tasten** (Szene, Playlist, Live, Blank, Test): antippen und
  loslassen. Die Taste bleibt orange, solange sie gewählt ist. Erneut antippen
  wählt sie ab.
- **Taster** (Next/Previous …): antippen. Nach *Next/Previous scene* wird die
  Markierung der zuvor gewählten Szene entfernt, ohne deren Off-Aktion
  auszulösen. Welche Szene jetzt läuft, steht in der Kopfzeile.
- **Halten** (heller/dunkler): Finger auf der Taste lassen. Nach kurzer
  Verzögerung regelt die Helligkeit in Schritten, beim Loslassen stoppt sie.
- **Schieberegler:** ziehen oder direkt auf die gewünschte Stelle tippen. Der
  Wert wird beim Ziehen laufend gesendet, beim Loslassen endgültig.
- **Scrollen:** Passen nicht alle Tasten auf den Bildschirm, mit dem Finger
  nach oben bzw. unten wischen. Am rechten Rand erscheint ein Scrollbalken.
  Beim Wischen löst keine Taste aus, Tasten schalten erst beim Loslassen ohne
  Bewegung.
- Wird ein Eingang über einen verdrahteten Kontakt ausgelöst, leuchtet seine
  Display-Taste ebenfalls.

**Seite Status:** die acht Angaben der Web-Übersicht (Geräte-IP, lokale
Adresse, PixLite-Controller online/angelegt, Anzahl Eingänge, WLAN mit
Signalstärke, freier Speicher, Firmware, Laufzeit). Scrollt nicht.

**Seite Inputs:** pro Eingang Aktivitätspunkt, Name, Quelle (*GPIO 43 NO* bzw.
*Touch only*), Verhalten (*Select*, *Button*, *Hold*, *Slider*) sowie On- und
Off-Aktion. Bei vielen Eingängen scrollbar.

## 6. WLAN wechseln, Recovery und Reset

- **WLAN nicht erreichbar:** Verbindet sich das Gerät 60 s nach dem Start nicht,
  öffnet es für **15 Minuten** den Zugangspunkt (orange Zeile im Display). Dort
  wie in Abschnitt 2 neue Zugangsdaten eintragen.
- **BOOT-Taste** (seitlich am Gerät) halten:

  | Haltedauer | Wirkung |
  |---|---|
  | 5–14 s | Passwort der Web-Oberfläche löschen und Recovery-Zugangspunkt für 15 Minuten öffnen |
  | 15–19 s | Werksreset (alle Einstellungen löschen) |
  | ab 20 s | abbrechen, nichts passiert |

- **Interface password** (Network → Advanced): schützt die Web-Oberfläche.
  Leer lassen heißt *kein Passwort*. Ein leeres Feld beim Speichern der
  Netzwerkdaten entfernt ein vorhandenes Passwort.

## 7. Wenn etwas nicht klappt

| Beobachtung | Ursache / Abhilfe |
|---|---|
| Kopfzeile bleibt bei „connecting…“ | SSID exakt prüfen (Groß-/Kleinschreibung), Netz muss 2,4 GHz senden, Router nicht auf „nur WPA3“. Nach 60 s öffnet sich der Zugangspunkt. |
| „No inputs configured“ auf Control | In der Web-Oberfläche unter Inputs Eingänge hinzufügen und speichern. |
| Aktionen lassen sich nicht speichern | Zuerst einen PixLite Mk3 anlegen. Jede Aktion braucht ein Ziel. |
| Mitte der Kopfzeile: „PixLite offline“ | PixLite nicht erreichbar: Netz, IP und Benutzer/Passwort des PixLite prüfen. |
| Taste reagiert anders als erwartet | Das Verhalten hängt von der **On-Aktion** ab (Tabelle in Abschnitt 3), nicht vom Kontakttyp. |
| Display bleibt dunkel | Bibliothek LovyanGFX (beim 3.5B auch GFX Library for Arduino) installiert? Sketch aus dem Ordner für das Touch-Board verwendet? |
| Display zeigt nur bunte Pixel, Touch reagiert nicht | Sketch für die andere Board-Variante aufgespielt. Aufdruck prüfen (3.5 oder 3.5B) und den passenden Ordner hochladen. |
| Speichern meldet „could not be saved to flash“ | Sketch ohne `partitions.csv` hochgeladen. Mit dem vollständigen Ordner erneut hochladen. |
| Seriellen Log ansehen | Arduino IDE → Serieller Monitor, 115200 Baud. |
