

# GTest

## Konfiguracja testów w CMake

W projekcie rejestrujemy testy w `core/CMakeLists.txt` za pomocą funkcji `add_gtest`, która opakowuje standardowe mechanizmy CMake i Google Test.

- **`add_executable`** – tworzy plik wykonywalny dla zestawu testów.
- **`target_link_libraries`** – dołącza biblioteki wymagane przez test. Funkcja `add_gtest` automatycznie podłącza `GTest::gtest` i `GTest::gtest_main`, jeśli nie definiujesz własnej funkcji `main()`.
- **`gtest_discover_tests`** – odkrywa przypadki testowe po zbudowaniu binarki i rejestruje je w CTest. Nie trzeba ręcznie aktualizować listy testów. Wyjątkiem mogą być problemy związane z cross-kompilacją.
- **`add_test()`** – alternatywny, ręczny sposób rejestracji testów, wymagający aktualizacji przy zmianach listy testów.

### Dodawanie nowego testu przez `add_gtest`

```cmake
add_gtest(
  NazwaTestu
  ${PROJECT_SOURCE_DIR}/sciezka/do/NazwaTestu.cc
  Core dl
  LABELS "integration" # opcjonalnie dla testów integracyjnych
  ENV_MOD "PYTHONPATH=path_list_prepend:${PROJECT_SOURCE_DIR}/utilities/python" # opcjonalnie
)
```

**Podział testów według rodzaju:**

- **Testy jednostkowe** – pomijają `LABELS "integration"` lub używają innej etykiety.
- **Testy integracyjne** – np. zależne od `Geant4`, `ROOT`, `ConfigSvc` lub `pybind11` – powinny być oznaczone etykietą `integration`.

## Pisanie testów

### Definiowanie przypadków testowych

Do definiowania testów służą makra:

- `TEST(CaseName, TestName)` – standardowy test.
- `TEST_F(CaseName, TestName)` – test korzystający z fixture, czyli wspólnej klasy przygotowującej środowisko testowe.

`TEST_F` stosuj, gdy wiele testów współdzieli kosztowną inicjalizację.

Przykładowa klasa fixture:

```cpp
class CaseName : public ::testing::Test {
protected:
  void SetUp() override {}
  void TearDown() override {}
};
```

### Asercje

Google Test udostępnia dwa podstawowe rodzaje asercji:

- **`EXPECT_*`** (np. `EXPECT_EQ`, `EXPECT_GT`) – rejestruje błąd, ale pozwala kontynuować wykonywanie bieżącego testu.
- **`ASSERT_*`** (np. `ASSERT_EQ`, `ASSERT_NE`) – przerywa bieżący test w przypadku niespełnienia warunku. Stosuj, gdy wykonanie kolejnych kroków nie miałoby sensu.

### Dostęp do prywatnych składowych

Dostęp do prywatnych składowych testowanej klasy można uzyskać za pomocą:

- Makra `FRIEND_TEST(CaseName, TestName)` z nagłówka `gtest/gtest_prod.h`.
- Deklaracji `friend class CaseName_TestName_Test;`.

## Gdzie i jak uruchamiać testy

Testy uruchamiaj z **katalogu głównego repozytorium**, w aktywnym środowisku `g4rt_devel`, wskazując katalog budowania za pomocą opcji `--test-dir build`.

Alternatywnie możesz przejść do katalogu `build/` i wywołać `ctest` bez opcji `--test-dir`.

### Uruchamianie testów

**Testy jednostkowe** – szybkie, wykonywane równolegle:

```bash
ctest --test-dir build -LE integration --output-on-failure --parallel 8
```

**Testy integracyjne** – wykonywane sekwencyjnie ze względu na współdzielone singletony i katalogi wyjściowe:

```bash
ctest --test-dir build -L integration --output-on-failure
```

**Pojedynczy test** – wyszukiwanie po nazwie:

```bash
ctest --test-dir build -R PatientTest --output-on-failure --verbose
```

### Przydatne opcje CTest

| Opcja | Opis |
|---|---|
| `--test-dir <dir>` | Katalog budowania zawierający testy, jeśli uruchamiasz CTest spoza niego. |
| `-R <pattern>` | Uruchamia tylko testy pasujące do wyrażenia regularnego. |
| `-L <label>` | Uruchamia testy z podaną etykietą, np. `integration`. |
| `-LE <label>` | Wyklucza testy z podaną etykietą. |
| `-E <pattern>` | Wyklucza testy pasujące do wzorca. |
| `-j <jobs>` / `--parallel <jobs>` | Określa liczbę równolegle uruchamianych procesów testowych. |
| `--output-on-failure` | Wyświetla pełny log tylko dla nieudanych testów. |
| `--schedule-random` | Uruchamia testy w losowej kolejności, co pomaga wykrywać zależności między testami. |
| `--repeat <count>` | Powtarza testy określoną liczbę razy. |

