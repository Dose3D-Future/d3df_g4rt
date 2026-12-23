# Walidacja konfiguracji TOML

Krótkie sprawdzenie plików `.toml` przed uruchomieniem symulacji — w edytorze, w CI oraz automatycznie przy starcie `g4rt` z flagą `-t`.

**Źródło prawdy i podejście:** docelowo pracujemy w modelu **schema-first** (najpierw schemat, potem zmiany w konfiguracji/kodzie). Jeśli jednak dojdzie do rozbieżności między schematem a kodem, schema zatrzyma symulację przed uruchomieniem.

W IDE zainstaluj rozszerzenie **Tombi**, aby podpowiedzi i błędy pojawiały się na bieżąco.

## Co robią pliki

- `data/schema/config.schema.json` — ogólny opis konfiguracji: jakie są sekcje, pola i ich typy. `required` mówi, co musi być podane, a `deprecated` oznacza pola nieużywane (przestarzałe).
- `data/schema/cross_service.schema.json` — zależności między sekcjami i opcjami (np. gdy `GeoSvc.BuildPatient` jest `true`, wymagana jest sekcja `PatientGeometry`).
- `data/schema/common/types.schema.json` — wspólne typy używane w wielu miejscach (np. wektory, materiały, ścieżki).
- `core/utilities/python/validate_toml.py` — uruchamia sprawdzanie ręcznie i w CI; wypisuje błędy oraz ostrzeżenia.
- `app/basic/main.cc` — odpala walidację automatycznie przed wczytaniem pliku w `g4rt`.
- `.github/workflows/validate-toml.yml` — sprawdza joby i pliki `TestJob_*.toml` na pushu oraz PR.
- `tombi.toml` — podpina schemat do plików w edytorze.

## Jak dodać własne pole

1. Najpierw zaktualizuj odpowiednią sekcję w `data/schema/config.schema.json` (typ, ewentualnie wspólny typ z `common/types.schema.json`).
2. Jeśli pole jest obowiązkowe, dopisz je do `required`.
3. Jeśli usuwasz obsługę starego pola, oznacz je jako `deprecated` zamiast od razu psuć stare joby.
4. Przetestuj skryptem `validate_toml.py` na istniejących plikach.

Dokumentacja składni schematów: [JSON Schema](https://json-schema.org/).

## Joby i testy

- **Pliki testowe (`TestJob_*.toml`):** pliki konfiguracyjne używane w testach powinny zaczynać się od `TestJob_*.toml` — tylko wtedy są automatycznie łapane przez CI oraz rozszerzenie Tombi w edytorze.