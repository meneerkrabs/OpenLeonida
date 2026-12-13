# Model favorites (XML): read-only menu slice

**Player Model Menu → Model favorites (XML)** opens the v0.6 Favorites browser.
First entry lists `/data/leonida/xml/favorites`; **Reload folder** requests a fresh
listing. Selecting a file reads and parses its Favorites XML, then shows its name,
author, and model hashes in file order. Use the **Model hash** choice to browse
hashes; it changes only the displayed index. The status row reports progress,
errors, empty folders, and omitted files. A failed reload keeps the last good list.

There is no Save, Apply, or Favorite current model action. The existing writer is
not a source of current favorites, and the menu has no verified capture/naming
contract for saving them. No game operation is dispatched from this page.

Host verification (delayed file-client stubs, no console):

```sh
python3 -m unittest discover -s LeonidaMenu/tests -p 'test_community_favorites*.py' -v
```
