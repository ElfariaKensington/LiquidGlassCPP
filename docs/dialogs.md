# Alerts & sheets

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/dialogs) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use an alert for a short decision and a sheet to edit a set of values.

## Ask before removing a bookmark
~~~cpp
lg::AlertPresenter alert;
lg::AlertOptions options;
options.headline = "Remove this bookmark?";
options.informativeText = "The original document stays on disk.";
options.actions = {{1, "Cancel", lg::AlertActionRole::Cancel},
                   {2, "Remove", lg::AlertActionRole::Destructive}};
options.cancelActionID = 1;
bool remove = false;
alert.present(options, [&](const lg::AlertResult& answer) {
    remove = answer.actionID == 2;
});
~~~

Keep the presenter and callback state alive. Only the explicit Remove ID should trigger removal. Escape can finish without a destructive action.

## Route dismissal
Pass input to the presenter first. Tick and draw while `isRendered()` remains true, including the closing animation. Avoid a second click handler over the action.

## Longer tasks
Give [ModalSheet](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-modalsheet) a `content` painter and `onInput` handler. Set dismissal policy and call `open()`. Keep edits pending until the user accepts them.
