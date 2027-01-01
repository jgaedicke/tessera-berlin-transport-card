# Abfahrtstafel für Tessera

Zeigt Abfahrten aus Home Assistant mit großer Uhrzeit und Zuglinie. Die Restzeit bezieht sich auf die erwartete Abfahrtszeit. Meldet der Anbieter eine positive Verspätung, steht sie als roter Minutenwert neben dem Ziel. Ein ausgefallener Zug zeigt statt der Restzeit **Ausfall**.

Beide Kacheltypen unterstützen Größen von 1×1 bis 4×4 und eine ganze Seite, soweit sie ins Raster passen. Kleine Kacheln zeigen weniger Abfahrten und lassen beim Platzmangel einen Ortszusatz in Klammern weg.

Im Tessera Manager kannst du unter **Layout** pro Kachel zwischen **Klassisch** und **Bahnhofstafel** wählen. Klassisch bleibt die Voreinstellung. Die Bahnhofstafel zeigt auf breiten Kacheln links die Linienplakette, in der Mitte das Ziel und rechts die Uhrzeit mit Restzeit und Status darunter. Auf schmalen Kacheln stehen Linie und Uhrzeit oben, Ziel und Status darunter. Die Plakettenfarbe folgt der Linienart, zum Beispiel Rot für RE/RB und Grün für S-Bahn.

## Set up

Übertrage diesen Plugin-Ordner nach `/config/tessera-plugins/departure_board/`. Öffne **Plugins** in Tessera, wähle **Abfahrtstafel** mit dem Hinweis **Test** und füge sie beim gewünschten Bildschirm hinzu. Tessera baut und aktualisiert dabei dessen Firmware. Ist das Plugin schon als Testordner installiert, ersetze die Plugin-Dateien und wähle unter **Plugins** beim Bildschirm **Erneut bauen**. Das Plugin braucht die Tessera-Plugin-API 0.39 oder neuer.

### Ein Berlin-Transport-Sensor pro Kachel

1. Füge im Tessera Manager auf der gewünschten Seite unter **Bibliothek → Plugins** die Kachel **Abfahrtstafel · Direktsensor** hinzu.
2. Wähle in den Einstellungen dieser Kachel den gewünschten Sensor aus, z. B. `sensor.brieselang_departures`.
3. Füge die Kachel bei Bedarf erneut hinzu und wähle für jede Kopie einen anderen Sensor. Verkleinere die Kacheln oder verteile sie auf mehrere Seiten. Speichere und sende das Layout.

Die Direktsensor-Kachel zeigt bis zu drei Abfahrten des ausgewählten Sensors. Die Berlin-Transport-Integration liefert ihr die Daten direkt. Für diesen Modus brauchst du keinen Blueprint und keinen Eintrag in `configuration.yaml`.

### Mehrere Sensoren auf einer gemeinsamen Tafel

Die Kachel **Abfahrtstafel** kombiniert über einen Home-Assistant-Sammelsensor die Abfahrten mehrerer Quellen und zeigt bis zu vier davon.

1. Kopiere den [Blueprint](../home-assistant/tessera_departures.yaml) nach `/config/blueprints/template/tessera/tessera_departures.yaml`.
2. Ergänze diesen Eintrag im vorhandenen `template:`-Block deiner Home-Assistant-Konfiguration. Falls es noch keinen solchen Block gibt, füge ihn wie hier gezeigt hinzu.

   ```yaml
   template:
     - use_blueprint:
         path: tessera/tessera_departures.yaml
         input:
           sources:
             - sensor.brieselang_departures
       name: Tessera Abfahrten
       unique_id: tessera_departures
   ```

   Weitere Berlin-Transport-Sensoren, auch Sensoren mit einem Richtungsfilter, kommen als zusätzliche Zeilen unter `sources`. Die Abfahrten werden zeitlich sortiert und bei identischer Haltestelle, Uhrzeit, Linie und Ziel zusammengeführt. Liefert eine Quelle keine Daten, werden die anderen weiter angezeigt.

3. Lade die Template-Entitäten in Home Assistant neu. Prüfe, dass `sensor.tessera_abfahrten` angelegt wurde und die Attribute `board_epochs`, `board_lines`, `board_destinations` und `board_delays` besitzt.
4. Lege auf der gewünschten Seite die Plugin-Kachel **Abfahrtstafel** an und wähle **Tessera Abfahrten** als Entität. Für die größte Darstellung gib der Kachel eine ganze Seite. Speichere und sende das Layout.

[Lokale Tessera-Plugins testen](https://github.com/MaxGramser/tessera-plugins/blob/main/docs/TESTING.md) · [Home-Assistant-Template-Blueprints](https://www.home-assistant.io/integrations/template/#using-blueprints)
