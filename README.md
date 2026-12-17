> **Note:** This documentation is currently written mostly in German. An English version is not available yet.

# Lüftersteuerung mit ESP32-H2

Eine komplette Steuerung für einen 12-V-Lüfter, selbst entwickelt vom Schaltungsentwurf über den Aufbau bis zur Software.

<img width="800"  alt="Lüfterprojekt_In Aktion" src="https://github.com/user-attachments/assets/cfb9a80a-d3b4-448f-91e2-272e1ec26b1d" />


## Funktionen

- Lüfter ein- und ausschalten und in vier Drehzahlstufen regeln
- Bedienung über Tasten am Gerät oder über das Webinterface
- Messung der tatsächlichen Drehzahl (etwa 900 bis 1700 U/min)
- Anzeige von Status (Aus, Ein, Störung), Stufe und Drehzahl

## Aufbau

<img width="800"  alt="Innenaufbau_Foto" src="https://github.com/user-attachments/assets/5ab43373-def1-4708-95d1-3fd2eb0a6cb3" />

- **Mikrocontroller:** ESP32-H2
- **Firmware (Schwerpunkt):** C/C++ mit PlatformIO
- **Webinterface:** eigenes Frontend mit HTML, CSS und JavaScript
- **Messschaltung:** eigene Schaltung, die das Tachosignal des Lüfters für den Mikrocontroller aufbereitet
- - **Schaltplan:** [mit KiCad erstellt (PDF)](hardware/Luefterprojekt_Schematic_V1.0.pdf)
- **Aufbau:** vorerst auf Lochraster

## Technische Details

- **Tachosignal:** Ein passiver Bandpass filtert das Signal, ein nachgeschalteter Schmitt-Trigger sorgt für die Einhaltung der Logikpegel und formt daraus saubere Schaltflanken für den Mikrocontroller.
- **Auslegung:** Die Schaltung habe ich selbst berechnet, am Oszilloskop gemessen und mit der Rechnung verglichen.
- **Filter in der Software:** Nur ausreichend lange Impulse werden gezählt.
- **Ablauf:** Nicht blockierende Zeitsteuerung mit `millis()`.


## Ausblick

- Code weiter überarbeiten und verbessern
- PI-Regelung, die eine vorgegebene Drehzahl selbstständig hält

## Video und Dokumentation

- [Video zum Projekt (YouTube)](https://www.youtube.com/playlist?list=PLLfFHp5WZ-mQ)
- [Ausführliche Dokumentation (Google Drive)](https://drive.google.com/drive/folders/1HOjPqmrQGWzZRl5nRJsuLHs8-Ofc6Z-y), auch zu den Abweichungen und offenen Punkten.
  > **Hinweis:** Die Codeausschnitte in der Dokumentation zeigen einen früheren Stand, aktuell ist der Code in diesem Repository.
