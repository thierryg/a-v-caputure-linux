# Internationalization

| Language | Code | File |
|---|---|---|
| English | `en` | Source text; the fallback |
| French | `fr` | `resources/i18n/lcs_fr.ts` |
| Spanish | `es` | `resources/i18n/lcs_es.ts` |
| German | `de` | `resources/i18n/lcs_de.ts` |
| Dutch | `nl` | `resources/i18n/lcs_nl.ts` |
| Portuguese | `pt` | `resources/i18n/lcs_pt.ts` |
| Italian | `it` | `resources/i18n/lcs_it.ts` |

The first start follows the system language. A choice in Settings → General is stored in `general.language` and applies immediately. Logs, `--help`, and identifiers stay in English so that reports are comparable.

## Workflow

1. Write source text in American English inside `tr()`. Use `%1` and `%n`, never string concatenation.
2. Run `make translations`. It calls `lupdate` and adds new strings to each `.ts` file.
3. Translate with Qt Linguist: `linguist resources/i18n/lcs_fr.ts`.
4. Build. `lrelease` compiles `.qm` files, which are embedded in the program.
5. Run `make test-gui`. The tests load every language and check the main window.

## Add a language

Add the code to the list in `scripts/update-translations.sh` and `resources/CMakeLists.txt`, and its name to the language list in `src/gui/SettingsPage.cpp`. Then follow the workflow.
