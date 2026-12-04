# AI Workstation

A C++ application / workstation for controlling and orchestrating local and cloud-based AI models (e.g., Llama, Gemini).

## Preface

I started this project because I was—and still am—curious about the possibilities of using AI in software development. 
After starting with a purely command-line-based application, I wanted to build a GUI around it, which then escalated quite a bit. 🤭

Once a basic system was in place, I also used the `ai_workstation` itself to expand it. With the workstation, 
you now come very close to the idea of aspect-oriented software development from the 70s/80s, just on a completely different level.

Since I am no longer in the workforce, I started this project out of pure curiosity and a desire for something new. 
Fortunately, there is no time or budget pressure behind it now, allowing creativity to run free.

I would be very happy if the project resonates with the community and is used either as a think tank or in production. 
To that end, I wish all AI enthusiasts lots of fun and success with the `ai_workstation`.

Oh, and one more thing:
This project originated from my many years of IT practice and is maintained by me in my spare time. 
Constructive exchange is welcome – however, please understand that I cannot provide regular support here.

## Features

- **Multi-Model Support:** Support for local instances (such as Ollama/Llama) and external APIs.
- **Workspace Management:** Flexible execution of tasks and requests within defined project directories.
- **GUI Control:** Graphical user interface for easy and clear operation.

## Prerequisites

The system was built on a Fedora 45 machine. 
A port to operating systems other than Linux is currently not planned.

- C++ Compiler (e.g., `g++` or `clang++`)
- `make`
- Optional: [Doxygen](https://doxygen.nl) for generating code documentation
- Optional: Locally running Llama/Ollama server (Default: `http://localhost:11434/v1`)
- Optional: An API key is required to use GEMINI. This must be stored as an environment variable in `~/.bashrc`:
  ```bash
  export GEMINI_API_KEY="your-api-key"
  ```

## Installation & Compilation

1. Clone the repository:
   ```bash
   git clone https://github.com/Gerhard-Dickmeis/ai_workstation.git
   cd ai_workstation
   ```

2. Build the project with `make`:
   ```bash
   make
   ```
   
3. If you are looking for a working configuration, 
   I recommend copying the files from the `config` folder directly to `~/.config/ai_workstation`.
   I have included a working configuration in the repository's `config` folder, which I also use myself when working with the workstation.
   This is particularly helpful regarding the settings for the built-in AI orchestrator.
   The workstation builds these files automatically on first startup, though the generated configuration might differ slightly; especially for the roles,
   some adjustment might be necessary depending on the AI used.
   However, please note step 4 if you intend to use speech synthesis!

   ```bash
   cd [path-to-downloaded-sources]/config
   cp -rf * ~/.config/ai_workstation
   ```
   
4. If you want to use voice output and input, I recommend checking out the `piper` and `whisper.cpp` repositories on GitHub, 
   where you can find suitable language models.
   
   👉 As a tip:
   Main repository (Code, installation & documentation): [https://github.com/rhasspy/piper](https://github.com/rhasspy/piper)
   Voice packages & ONNX models (incl. Thorsten voices): [https://huggingface.co/rhasspy/piper-voices](https://huggingface.co/rhasspy/piper-voices)
   [https://github.com/ggml-org/whisper.cpp](https://github.com/ggml-org/whisper.cpp)

   Finally, the models and language modules must be placed in the `~/.config/ai_workstation/models` folder.
     
   I would have liked to include these directly, but GitHub has its limits there, hence this small workaround 😒
   
   If you do not want to use speech synthesis, you can edit the entry in `~/.config/ai_workstation/projekt.ini`:
   ```ini
   [Voice]
   Enabled = 1
   ```
   and change it to `Enabled = 0`.
   
   This disables the module. Once everything is installed, you can re-enable the voice modules via the menu `Tools -> Sprachsystem` (or `Voice System`) and talk to the workstation.

## Usage

```bash
./ai_workstation [OPTIONS]
```

### Important Parameters

No command-line parameters are accepted other than `--help`.

### Example

```bash
./ai_workstation --help
```

## Documentation

If Doxygen is installed, the documentation can be generated using the included `Doxyfile`:

```bash
doxygen Doxyfile
```

## Project Structure

```text
ai_workstation/
├── include/    # Header files (.h / .hpp)
├── src/        # Source code (.cpp)
├── lib/        # External libraries / dependencies
├── Makefile    # Build configuration
└── Doxyfile    # Doxygen configuration
```
