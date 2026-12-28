# AI Workstation

A C++ application / workstation for controlling and orchestrating local and cloud-based AI models (e.g. Llama, Gemini).

## Foreword

I started this project because I was and still am curious about the possibilities of using AI in software development.
After initially creating a purely command-line-based application, I wanted to build a GUI around it—which then escalated significantly. 🤭

Once a solid base system was in place, I also used the ai_workstation to extend itself. With this workstation,
one comes very close to the ideas of aspect-oriented software development from the 70s and 80s, just on a completely different level.

Since I am no longer part of the active workforce, I started this project out of pure curiosity and a desire to explore new things.
Fortunately, there are no time or budget constraints involved, allowing full creative freedom.

I would be delighted if the project resonates with the community and is used either as a think tank or in production.
I wish all AI enthusiasts lots of fun and success with the ai_workstation.

Oh, and:
This project is based on my many years of IT experience and is maintained by me in my spare time.
Constructive feedback and exchange are welcome—however, please understand that I cannot provide regular support.

## Features

- **Multi-Model Support:** Support for local instances (such as Ollama/Llama) and external APIs.
- **Workspace Management:** Flexible execution of tasks and requests within defined project directories.
- **GUI Control:** Graphical user interface for simple and clear operation.

## Prerequisites

The system was developed on a Fedora 45 machine.
Porting to operating systems other than Linux is currently not planned.
Although: see 'Outlook' below. Maybe someone is interested...


- C++ Compiler (e.g. `g++` or `clang++`)
- `make`
- Optional: [Doxygen](https://doxygen.nl) to generate the code documentation
- Optional: Locally running Llama/Ollama server (default: `http://localhost:11434/v1`)
- Optional: An API key is required to use GEMINI. This must be stored as an environment variable in `~/.bashrc`:
  ```bash
  export GEMINI_API_KEY="your-api-key"
  ```

## Installation & Compilation

Important: Several development packages must be installed first.

   ```bash
   sudo dnf install gtkmm4.0-devel gtksourceview5-devel libcurl-devel clang-devel nlohmann-json-devel rpmbuild
   ```
   This installs the necessary packages required for compilation.

1. Clone repository:
   ```bash
   git clone https://github.com/Gerhard-Dickmeis/ai_workstation.git
   cd ai_workstation
   ```

2. Build project using `make`:
   ```bash
   make
   ```
   
3. If you are looking for a working configuration,
   I recommend copying the files in the `config` folder directly to `~/username/.config/ai_workstation`.
   I have provided a working configuration in the repository's `config` folder, which I also use for working with the workstation.
   This is particularly helpful regarding the settings of the built-in AI orchestrator.
   The workstation generates these files automatically on first launch, but the generated configuration may differ slightly—especially roles might require adjustments depending on the AI used.
   However, please note point 4 if you plan to use speech synthesis!

   ```bash
   cd [path-to-downloaded-sources]/config
   cp -rf * ~/.config/ai_workstation
   ```
   
4. If you want to use speech input and output, I recommend checking out the piper and whisper.cpp repositories on GitHub.
   There you can find suitable voice and speech models.
   
   👉 Tips:
   Main repository (code, installation & documentation): [https://github.com/rhasspy/piper](https://github.com/rhasspy/piper)
   Voice packages & ONNX models (incl. Thorsten voices): [https://huggingface.co/rhasspy/piper-voices](https://huggingface.co/rhasspy/piper-voices)
   https://github.com/ggml-org/whisper.cpp

   Ultimately, the models and voice modules must be stored in the directory `~/.config/ai_workstation/models`.
     
   I would have liked to ship them with the repository, but GitHub has file size limits, hence this little workaround 😒
   
   If you do not want to use speech synthesis, you can edit the following entry in `~/.config/ai_workstation/projekt.ini`:
   ```ini
   [Voice]
   Enabled = 1
   ```
   and change it to `Enabled = 0`.
   
   This disables the module. Once everything is installed, the speech modules can be re-enabled via the menu **Tools -> Sprachsystem** (Speech System) to talk with the workstation.

## Usage

```bash
./ai_workstation [OPTIONS]
```

### Important Parameters

No command-line parameters other than `--help` are accepted.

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
├── include/                 # Header files (.h / .hpp)
├── src/                     # Source code (.cpp)
├── lib/                     # External libraries / dependencies
├── po/                      # Translation files
├── Makefile                 # Build configuration
├── setup_third_party.sh     # Get and compile the speach modules
└── Doxyfile                 # Doxygen configuration
```

## Outlook

The system is now quite mature, and it would be great to port it to Windows as well.
Attached is the file `Porting_to_Windows.md`, which outlines a corresponding migration path.
If you feel like it, feel free to give it a try!
This should be completely and fairly effortlessly doable using the workstation itself.

Good luck and have fun!