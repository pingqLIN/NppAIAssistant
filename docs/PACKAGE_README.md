# NppAIAssistant 0.3.0.0 for Windows x64

NppAIAssistant adds an AI workbench to Notepad++. Choose an AI service, prepare a prompt, and review the reply before using it in the editor.

## Install or upgrade

1. Use x64 Notepad++. Save your work and close all Notepad++ windows.
2. If upgrading, back up the existing DLL and your plugin settings outside the `plugins` directory. The default settings file is `%AppData%\Notepad++\plugins\config\NppAIAssistant.ini`.
3. Extract the DLL from the ZIP and place it at `plugins/NppAIAssistant/NppAIAssistant.dll` inside your Notepad++ folder. Start Notepad++ and look for **NppAIAssistant** in the **Plugins** menu.

After upgrading, open the plugin settings and check your selected service, model, and prompt preferences before sending a request.

## Set up and use the workbench

1. In the plugin settings, select an AI service and model. If applicable, enter the service base URL and any required API key.
2. Open the workbench and enter an instruction, or run an AI action on text you select in Notepad++. Turn on **Preview before send** to check the assembled prompt and included context before sending.
3. Review the reply. If you choose to write it into the editor, check the destination and the result.

Use the prompt sections in **Settings** to adjust how prompts are assembled. **Apply** saves changes without closing Settings. **Cancel** discards changes made since the last successful save. The preview shows an estimated input token count, not a provider usage or billing total.

## Data and privacy

A request sends the assembled prompt and any included context, such as selected text, to the AI service you configured. That service determines how it processes and retains the request and whether charges apply. Use a trusted endpoint. Plain HTTP can send request content and credentials without encryption.

Stored API keys are protected with Windows DPAPI. Only enter API keys in the designated API key field. Do not place other secrets in prompt preferences or saved prompts.

## Troubleshooting

- **Plugin missing** — check the x64 architecture and the DLL location, then restart Notepad++.
- **Request fails** — check the service URL, API key if required, and model availability. Open **Connection Log** from the workbench menu to check the failing stage. Before sharing diagnostic details, remove credentials, prompt text, and document content.

License terms are in the included `LICENSE` file. [Report an issue](https://github.com/pingqLIN/NppAIAssistant/issues).
