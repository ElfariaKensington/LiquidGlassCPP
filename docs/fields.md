# Edit text and search

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/fields) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Let the field own the caret and selection. Store the string that should survive navigation in your model.

## Configure editors
~~~cpp
lg::TextField title;
title.frame = {24, 48, 270, 34};
title.placeholder = "Document title";
title.setValue("Draft");
lg::SearchField query;
query.frame = {24, 94, 270, 36};
query.placeholder = "Find a document";
std::string filter;
query.onChange = [&](std::string value) { filter = value; };
lg::TextArea notes;
notes.frame = {24, 148, 270, 152};
notes.config.wrap = true;
notes.setValue("Ideas\nQuestions");
~~~

## Keep the caret stable
Use `onChange` for filtering, `onSubmit` for a deliberate action and `onCancel` for dismissal. Replacing a field’s text after every keystroke can disturb the selection.

## Mask a password
Use `lg::SecureTextField`. See `clearSecret()` and `clearsOnDismiss` in [BasicTextField](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-basictextfield). Keep secret values out of previews and logs. Check each editor’s `input` and `draw` overload in [the API](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api).
