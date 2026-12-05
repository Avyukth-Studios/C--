#include "../Backend/Transpiler.h"
#include "../Include/includes.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace
{
namespace fs = std::filesystem;

std::string LowercaseExtension(const fs::path& path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char character) {
                       return static_cast<char>(std::tolower(character));
                   });
    return extension;
}

void AddSource(const fs::path& path, std::set<std::string>& seen, std::vector<fs::path>& files)
{
    std::error_code error;
    const fs::path canonical = fs::weakly_canonical(path, error);
    if (error)
    {
        throw std::runtime_error("Cannot resolve source path: " + path.string());
    }

    if (LowercaseExtension(canonical) != ".cbase")
    {
        throw std::runtime_error("Source file must use the .cbase extension: " + path.string());
    }
    if (seen.insert(canonical.string()).second)
    {
        files.push_back(canonical);
    }
}

std::vector<fs::path> CollectSources(const std::vector<fs::path>& inputs)
{
    std::set<std::string> seen;
    std::vector<fs::path> files;

    for (const fs::path& input : inputs)
    {
        std::error_code error;
        if (fs::is_regular_file(input, error))
        {
            AddSource(input, seen, files);
        }
        else if (fs::is_directory(input, error))
        {
            fs::recursive_directory_iterator current(input, fs::directory_options::none, error);
            const fs::recursive_directory_iterator end;
            if (error)
            {
                throw std::runtime_error("Cannot read directory: " + input.string());
            }
            while (current != end)
            {
                if (current->is_regular_file(error) && !error)
                {
                    if (LowercaseExtension(current->path()) == ".cbase")
                    {
                        AddSource(current->path(), seen, files);
                    }
                }
                if (error)
                {
                    throw std::runtime_error("Cannot inspect source path: " +
                                             current->path().string());
                }
                current.increment(error);
                if (error)
                {
                    throw std::runtime_error("Cannot traverse directory: " + input.string());
                }
            }
        }
        else
        {
            throw std::runtime_error("Input path does not exist or is not readable: " +
                                     input.string());
        }
    }

    std::sort(files.begin(), files.end(),
              [](const fs::path& left, const fs::path& right) {
                  return left.generic_string() < right.generic_string();
              });
    if (files.empty())
    {
        throw std::runtime_error("No .cbase source files were found");
    }
    return files;
}

std::string CaptureStandardError(const std::function<void()>& operation)
{
    std::ostringstream captured;
    std::streambuf* previous = std::cerr.rdbuf(captured.rdbuf());
    try
    {
        operation();
    }
    catch (...)
    {
        std::cerr.rdbuf(previous);
        throw;
    }
    std::cerr.rdbuf(previous);
    return captured.str();
}

std::string ParseSourceText(const std::string& source, const fs::path& sourcePath,
                            Parser& parser)
{
    Lexer::tokens.clear();
    Lexer::CurrentFile = sourcePath.string();
    Lexer lexer;
    size_t characterIndex = 0;
    const std::string lexerDiagnostics =
        CaptureStandardError([&] { lexer.lexer(source, characterIndex); });
    if (!lexerDiagnostics.empty())
    {
        return sourcePath.string() + ":" + std::to_string(Lexer::CurrentLine) + ":" +
               std::to_string(Lexer::CurrentColumn) + ":\n" + lexerDiagnostics;
    }

    std::ostringstream diagnostics;
    int tokenIndex = 0;
    while (static_cast<size_t>(tokenIndex) < Lexer::tokens.size())
    {
        const int previousIndex = tokenIndex;
        const Lexer::Tokens sourceToken = Lexer::tokens[static_cast<size_t>(tokenIndex)];
        const std::string parseDiagnostics =
            CaptureStandardError([&] { parser.parser(tokenIndex); });
        if (!parseDiagnostics.empty())
        {
            diagnostics << sourceToken.SourceFile << ':' << sourceToken.Line << ':'
                        << sourceToken.Column << ":\n" << parseDiagnostics;
        }
        if (tokenIndex <= previousIndex)
        {
            diagnostics << "Parser failed to advance in " << sourcePath.string() << '\n';
            break;
        }
    }
    return diagnostics.str();
}

std::string GenerateCpp(const std::vector<fs::path>& inputs,
                        std::vector<fs::path>* compiledSources = nullptr)
{
    const std::vector<fs::path> sourceFiles = CollectSources(inputs);
    Parser parser;
    for (const fs::path& sourcePath : sourceFiles)
    {
        std::ifstream input(sourcePath, std::ios::binary);
        if (!input)
        {
            throw std::runtime_error("Cannot open source file: " + sourcePath.string());
        }
        const std::string source((std::istreambuf_iterator<char>(input)),
                                 std::istreambuf_iterator<char>());
        const std::string diagnostics = ParseSourceText(source, sourcePath, parser);
        if (!diagnostics.empty())
        {
            throw std::runtime_error(diagnostics);
        }
    }
    if (compiledSources != nullptr)
    {
        *compiledSources = sourceFiles;
    }
    return CBaseBackend::Transpiler().Transpile(parser.Program);
}

std::string ValidateSourceText(const std::string& source, const fs::path& sourcePath)
{
    Parser parser;
    const std::string diagnostics = ParseSourceText(source, sourcePath, parser);
    if (!diagnostics.empty())
    {
        return diagnostics;
    }
    try
    {
        CBaseBackend::Transpiler().Transpile(parser.Program);
    }
    catch (const std::exception& error)
    {
        return std::string("CBase cannot compile this source yet: ") + error.what() + '\n';
    }
    return {};
}

std::string JoinLines(const std::vector<std::string>& lines);

class DebouncedEditorValidation
{
public:
    explicit DebouncedEditorValidation(const fs::path& path)
        : path_(path), worker_([this]() { Run(); })
    {
    }

    ~DebouncedEditorValidation()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
            pending_ = false;
        }
        condition_.notify_one();
        worker_.join();
    }

    void Schedule(const std::vector<std::string>& lines)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            lines_ = lines;
            ++revision_;
            pending_ = true;
        }
        condition_.notify_one();
    }

    void Cancel()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++revision_;
            pending_ = false;
        }
        condition_.notify_one();
    }

private:
    void Run()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        while (!stopping_)
        {
            condition_.wait(lock, [this]() { return stopping_ || pending_; });
            if (stopping_)
            {
                return;
            }

            const std::size_t revision = revision_;
            const auto deadline = std::chrono::steady_clock::now() +
                                  std::chrono::seconds(2);
            if (condition_.wait_until(lock, deadline, [this, revision]() {
                    return stopping_ || !pending_ || revision_ != revision;
                }))
            {
                continue;
            }

            const std::vector<std::string> lines = lines_;
            pending_ = false;
            lock.unlock();

            std::string diagnostics;
            try
            {
                diagnostics = ValidateSourceText(JoinLines(lines), path_);
            }
            catch (const std::exception& error)
            {
                diagnostics = std::string("CBase validation failed: ") + error.what() + '\n';
            }

            lock.lock();
            if (stopping_)
            {
                return;
            }
            if (revision_ != revision)
            {
                continue;
            }

            lock.unlock();
            std::cout << '\n';
            if (diagnostics.empty())
            {
                std::cout << "C-- syntax and backend validation: OK\n";
            }
            else
            {
                std::cout << diagnostics
                          << "Draft has validation errors; continue editing. "
                             "The file will not save until valid.\n";
            }
            std::cout << "Line " << (lines.size() + 1)
                      << " (Enter adds line; :save saves) > " << std::flush;
            lock.lock();
        }
    }

    const fs::path& path_;
    std::mutex mutex_;
    std::condition_variable condition_;
    std::vector<std::string> lines_;
    std::size_t revision_ = 0;
    bool pending_ = false;
    bool stopping_ = false;
    std::thread worker_;
};

void PrintUsage()
{
    std::cout << "Usage:\n"
                 "  cbase create <file.cbase>\n"
                 "  cbase edit <file.cbase>\n"
                 "  cbase compile <file.cbase|directory ...> [-o output.cpp]\n"
                 "  cbase run <file.cbase|directory ...>\n"
                 "  cbase --help\n"
                 "  cbase --version\n"
                 "  cbase exit\n"
                 "With no arguments, cbase opens its restricted command prompt.\n"
                 "Directories are searched recursively for .cbase files.\n";
}

void PrintVersion()
{
    std::cout << "Version: 1.0\n"
                 "Type: Transpiler\n"
                 "Compiler Version: V1\n";
}

std::vector<std::string> SplitLines(const std::string& source)
{
    std::vector<std::string> lines;
    std::istringstream input(source);
    std::string line;
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

std::string JoinLines(const std::vector<std::string>& lines)
{
    std::ostringstream source;
    for (const std::string& line : lines)
    {
        source << line << '\n';
    }
    return source.str();
}

std::string ReadFile(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open file: " + path.string());
    }
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
}

void WriteFile(const fs::path& path, const std::string& contents)
{
    std::error_code error;
    if (!path.parent_path().empty())
    {
        fs::create_directories(path.parent_path(), error);
        if (error)
        {
            throw std::runtime_error("Cannot create directory: " +
                                     path.parent_path().string());
        }
    }

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output)
    {
        throw std::runtime_error("Cannot write file: " + path.string());
    }
    output << contents;
    if (!output)
    {
        throw std::runtime_error("Failed while writing file: " + path.string());
    }
}

bool ParseEditorCommand(const std::string& input, const std::string& command,
                        std::size_t& lineNumber, std::string& text)
{
    if (input.compare(0, command.size(), command) != 0 ||
        (input.size() > command.size() && input[command.size()] != ' '))
    {
        return false;
    }
    std::istringstream arguments(input.substr(command.size()));
    if (!(arguments >> lineNumber))
    {
        throw std::runtime_error("Expected a 1-based line number after " + command);
    }
    std::getline(arguments, text);
    if (!text.empty() && text.front() == ' ')
    {
        text.erase(text.begin());
    }
    return true;
}

bool EditSourceFile(const fs::path& requestedPath, bool create)
{
    if (LowercaseExtension(requestedPath) != ".cbase")
    {
        throw std::runtime_error("CBase source files must use the .cbase extension");
    }

    std::error_code error;
    const fs::path path = fs::absolute(requestedPath, error);
    if (error)
    {
        throw std::runtime_error("Cannot resolve file path: " + requestedPath.string());
    }
    if (create && fs::exists(path, error))
    {
        throw std::runtime_error("File already exists: " + path.string());
    }
    if (error)
    {
        throw std::runtime_error("Cannot inspect file path: " + path.string());
    }

    std::vector<std::string> lines;
    if (!create)
    {
        lines = SplitLines(ReadFile(path));
    }

    std::cout << "CBase editor: " << path.string() << "\n"
                 "Type C-- source, or use :help, :show, :insert, :replace, :delete,\n"
                 ":save, or :cancel. Validation runs after 2 seconds without changes;\n"
                 "saving is allowed only when validation passes.\n";

    DebouncedEditorValidation validation(path);
    while (true)
    {
        std::cout << "Line " << (lines.size() + 1)
                  << " (Enter adds line; :save saves) > " << std::flush;
        std::string input;
        if (!std::getline(std::cin, input))
        {
            return false;
        }

        if (input == ":cancel")
        {
            return false;
        }
        if (input == ":help")
        {
            std::cout << ":show\n:insert <line> <source>\n:replace <line> <source>\n"
                         ":delete <line>\n:save\n:cancel\n";
            continue;
        }
        if (input == ":show")
        {
            for (std::size_t index = 0; index < lines.size(); ++index)
            {
                std::cout << (index + 1) << " | " << lines[index] << '\n';
            }
            continue;
        }
        if (input == ":save")
        {
            validation.Cancel();
            const std::string diagnostics = ValidateSourceText(JoinLines(lines), path);
            if (!diagnostics.empty())
            {
                std::cerr << diagnostics
                          << "Fix the source before saving, or use :cancel.\n";
                continue;
            }
            WriteFile(path, JoinLines(lines));
            std::cout << "Saved " << path.string() << '\n';
            return true;
        }

        std::size_t lineNumber = 0;
        std::string text;
        bool sourceChanged = false;
        try
        {
            if (ParseEditorCommand(input, ":insert", lineNumber, text))
            {
                if (lineNumber == 0 || lineNumber > lines.size() + 1)
                {
                    throw std::runtime_error("Insert line is outside the current source");
                }
                lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(lineNumber - 1), text);
                sourceChanged = true;
            }
            else if (ParseEditorCommand(input, ":replace", lineNumber, text))
            {
                if (lineNumber == 0 || lineNumber > lines.size())
                {
                    throw std::runtime_error("Replace line is outside the current source");
                }
                lines[lineNumber - 1] = text;
                sourceChanged = true;
            }
            else if (ParseEditorCommand(input, ":delete", lineNumber, text))
            {
                if (lineNumber == 0 || lineNumber > lines.size() || !text.empty())
                {
                    throw std::runtime_error("Delete requires one existing line number");
                }
                lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(lineNumber - 1));
                sourceChanged = true;
            }
            else if (!input.empty() && input[0] == ':')
            {
                throw std::runtime_error("Unknown editor command; use :help");
            }
            else
            {
                lines.push_back(input);
                sourceChanged = true;
            }
        }
        catch (const std::exception& error)
        {
            std::cerr << error.what() << '\n';
            continue;
        }

        if (sourceChanged)
        {
            validation.Schedule(lines);
        }
    }
    }

    void CompileCommand(const std::vector<std::string>& arguments)
    {
        std::vector<fs::path> inputs;
        fs::path outputPath = "cbase_out.cpp";
        for (std::size_t index = 0; index < arguments.size(); ++index)
        {
            const std::string& argument = arguments[index];
            if (argument == "-o" || argument == "--output")
            {
                if (index + 1 >= arguments.size())
                {
                    throw std::runtime_error("Missing output path after " + argument);
                }
                outputPath = arguments[++index];
            }
            else if (!argument.empty() && argument[0] == '-')
            {
                throw std::runtime_error("Unknown compile option: " + argument);
            }
            else
            {
                inputs.emplace_back(argument);
            }
        }
        if (inputs.empty())
        {
            throw std::runtime_error("Compile requires at least one .cbase file or directory");
        }

        std::vector<fs::path> sourceFiles;
        const std::string generated = GenerateCpp(inputs, &sourceFiles);
        std::error_code error;
        const fs::path resolvedOutput = fs::weakly_canonical(outputPath, error);
        if (!error &&
            std::find(sourceFiles.begin(), sourceFiles.end(), resolvedOutput) != sourceFiles.end())
        {
            throw std::runtime_error("Output path cannot overwrite a .cbase source file");
        }
        WriteFile(outputPath, generated);
        std::cout << "Generated " << outputPath.string() << " from "
                  << sourceFiles.size() << " .cbase file(s)\n";
    }

    #ifdef _WIN32
    std::wstring QuoteWindowsArgument(const std::wstring& argument)
    {
        std::wstring quoted = L"\"";
        std::size_t backslashes = 0;
        for (wchar_t character : argument)
        {
            if (character == L'\\')
            {
                ++backslashes;
                continue;
            }
            if (character == L'"')
            {
                quoted.append(backslashes * 2 + 1, L'\\');
                quoted += L'"';
                backslashes = 0;
                continue;
            }
            quoted.append(backslashes, L'\\');
            backslashes = 0;
            quoted += character;
        }
        quoted.append(backslashes * 2, L'\\');
        quoted += L'"';
        return quoted;
    }

    int RunProcess(const fs::path& executable, const std::vector<std::wstring>& arguments,
                   const fs::path& workingDirectory = {})
    {
        std::wstring commandLine = QuoteWindowsArgument(executable.wstring());
        for (const std::wstring& argument : arguments)
        {
            commandLine += L' ';
            commandLine += QuoteWindowsArgument(argument);
        }
        std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
        mutableCommandLine.push_back(L'\0');

        STARTUPINFOW startupInfo{};
        startupInfo.cb = sizeof(startupInfo);
        PROCESS_INFORMATION processInfo{};
        const std::wstring workingDirectoryString =
            workingDirectory.empty() ? std::wstring{} : workingDirectory.wstring();
        if (!CreateProcessW(executable.c_str(), mutableCommandLine.data(), nullptr, nullptr, FALSE, 0,
                            nullptr,
                            workingDirectory.empty() ? nullptr : workingDirectoryString.c_str(),
                            &startupInfo, &processInfo))
        {
            throw std::runtime_error("Could not start " + executable.string() + " (Windows error " +
                                     std::to_string(GetLastError()) + ")");
        }

        const DWORD waitResult = WaitForSingleObject(processInfo.hProcess, INFINITE);
        if (waitResult != WAIT_OBJECT_0)
        {
            const DWORD error = GetLastError();
            CloseHandle(processInfo.hThread);
            CloseHandle(processInfo.hProcess);
            throw std::runtime_error("Waiting for " + executable.string() +
                                     " failed (Windows error " + std::to_string(error) + ")");
        }
        DWORD exitCode = 1;
        const BOOL gotExitCode = GetExitCodeProcess(processInfo.hProcess, &exitCode);
        CloseHandle(processInfo.hThread);
        CloseHandle(processInfo.hProcess);
        if (!gotExitCode)
        {
            throw std::runtime_error("Could not read the exit code for " + executable.string());
        }
        return static_cast<int>(exitCode);
    }

    fs::path FindCMakeExecutable()
    {
        std::vector<fs::path> roots;
        const wchar_t* programFilesX86 = _wgetenv(L"ProgramFiles(x86)");
        const wchar_t* programFiles = _wgetenv(L"ProgramW6432");
        if (programFilesX86 != nullptr)
        {
            roots.emplace_back(fs::path(programFilesX86) / "Microsoft Visual Studio");
            roots.emplace_back(fs::path(programFilesX86) / "CMake" / "bin" / "cmake.exe");
        }
        if (programFiles != nullptr)
        {
            roots.emplace_back(fs::path(programFiles) / "Microsoft Visual Studio");
            roots.emplace_back(fs::path(programFiles) / "CMake" / "bin" / "cmake.exe");
        }

        for (const fs::path& root : roots)
        {
            if (root.filename() == "cmake.exe" && fs::is_regular_file(root))
            {
                return root;
            }
            std::error_code error;
            if (!fs::is_directory(root, error))
            {
                continue;
            }
            for (fs::directory_iterator year(root, error), end; !error && year != end;
                 year.increment(error))
            {
                for (fs::directory_iterator instance(year->path(), error), instanceEnd;
                     !error && instance != instanceEnd; instance.increment(error))
                {
                    const fs::path candidate =
                        instance->path() / "Common7" / "IDE" / "CommonExtensions" / "Microsoft" /
                        "CMake" / "CMake" / "bin" / "cmake.exe";
                    if (fs::is_regular_file(candidate, error) && !error)
                    {
                        return candidate;
                    }
                    error.clear();
                }
                error.clear();
            }
        }

        std::vector<wchar_t> found(32768);
        const DWORD length = SearchPathW(nullptr, L"cmake.exe", nullptr,
                                         static_cast<DWORD>(found.size()), found.data(), nullptr);
        if (length != 0 && length < found.size())
        {
            return fs::path(std::wstring(found.data(), length));
        }
        throw std::runtime_error("CMake was not found. Install CMake to use 'cbase run'.");
    }

    fs::path RuntimeHeaderDirectory()
    {
        std::vector<wchar_t> executablePath(32768);
        const DWORD length = GetModuleFileNameW(nullptr, executablePath.data(),
                                                static_cast<DWORD>(executablePath.size()));
        if (length == 0 || length >= executablePath.size())
        {
            throw std::runtime_error("Could not resolve the CBase executable path");
        }
        const fs::path directory =
            fs::path(std::wstring(executablePath.data(), length)).parent_path();
        if (!fs::is_regular_file(directory / "CBaseRuntime.h"))
        {
            throw std::runtime_error("CBaseRuntime.h must be next to cbase.exe to use 'cbase run'");
        }
        return directory;
    }

    std::string EscapeCMakeString(const std::string& value)
    {
        std::string escaped;
        for (char character : value)
        {
            if (character == '"' || character == '\\')
            {
                escaped += '\\';
            }
            if (character == ';')
            {
                escaped += '\\';
            }
            escaped += character == '\\' ? '/' : character;
        }
        return escaped;
    }

    class TemporaryDirectory
    {
      public:
        TemporaryDirectory()
        {
            std::error_code error;
            const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
            const fs::path temporaryRoot = localAppData != nullptr
                                               ? fs::path(localAppData) / "CBase" / "Run"
                                               : fs::temp_directory_path(error);
            if (error || temporaryRoot.empty())
            {
                throw std::runtime_error("Cannot locate a temporary CBase run directory");
            }
            const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
            path_ = temporaryRoot / ("cbase-run-" + std::to_string(GetCurrentProcessId()) + "-" +
                                     std::to_string(nonce));
            if (!fs::create_directories(path_, error) || error)
            {
                throw std::runtime_error("Cannot create a temporary run directory");
            }
        }

        ~TemporaryDirectory()
        {
            std::error_code error;
            fs::remove_all(path_, error);
        }

        const fs::path& Path() const
        {
            return path_;
        }

      private:
        fs::path path_;
    };

    int RunCommand(const std::vector<std::string>& arguments)
    {
        if (arguments.empty())
        {
            throw std::runtime_error("Run requires at least one .cbase file or directory");
        }
        std::vector<fs::path> inputs;
        for (const std::string& argument : arguments)
        {
            if (!argument.empty() && argument[0] == '-')
            {
                throw std::runtime_error("Run does not accept compiler options: " + argument);
            }
            inputs.emplace_back(argument);
        }

        const std::string generated = GenerateCpp(inputs);
        const fs::path runtimeDirectory = RuntimeHeaderDirectory();
        TemporaryDirectory temporary;
        const fs::path sourcePath = temporary.Path() / "program.cpp";
        const fs::path buildDirectory = temporary.Path() / "build";
        WriteFile(sourcePath, generated);

        const std::string cmakeLists =
            "cmake_minimum_required(VERSION 3.16)\n"
            "project(CBaseProgram LANGUAGES CXX)\n"
            "add_executable(cbase_program \"program.cpp\")\n"
            "target_compile_features(cbase_program PRIVATE cxx_std_17)\n"
            "target_include_directories(cbase_program PRIVATE \"" +
            EscapeCMakeString(runtimeDirectory.generic_string()) + "\")\n";
        WriteFile(temporary.Path() / "CMakeLists.txt", cmakeLists);

        const fs::path cmake = FindCMakeExecutable();
        int status = RunProcess(cmake, {L"-S", temporary.Path().wstring(), L"-B",
                                        buildDirectory.wstring()});
        if (status != 0)
        {
            throw std::runtime_error("C++ configuration failed with exit code " +
                                     std::to_string(status));
        }
        status = RunProcess(cmake, {L"--build", buildDirectory.wstring(), L"--config", L"Release"});
        if (status != 0)
        {
            throw std::runtime_error("C++ build failed with exit code " + std::to_string(status));
        }

        fs::path executable = buildDirectory / "Release" / "cbase_program.exe";
        if (!fs::is_regular_file(executable))
        {
            executable = buildDirectory / "cbase_program.exe";
        }
        if (!fs::is_regular_file(executable))
        {
            throw std::runtime_error("C++ build succeeded but the program executable was not found");
        }
        return RunProcess(executable, {}, temporary.Path());
    }
    #else
    int RunCommand(const std::vector<std::string>&)
    {
        throw std::runtime_error("'cbase run' is currently supported on Windows only");
    }
    #endif

    std::vector<std::string> SplitCommandLine(const std::string& line)
    {
        std::vector<std::string> arguments;
        std::string current;
        bool quoted = false;
        for (char character : line)
        {
            if (character == '"')
            {
                quoted = !quoted;
            }
            else if (std::isspace(static_cast<unsigned char>(character)) && !quoted)
            {
                if (!current.empty())
                {
                    arguments.push_back(current);
                    current.clear();
                }
            }
            else
            {
                current += character;
            }
        }
        if (quoted)
        {
            throw std::runtime_error("Unclosed double quote in command");
        }
        if (!current.empty())
        {
            arguments.push_back(current);
        }
        return arguments;
    }

    bool DispatchCommand(const std::vector<std::string>& arguments)
    {
        if (arguments.empty())
        {
            return true;
        }
        const std::string& command = arguments.front();
        if (command == "exit" || command == "quit")
        {
            return false;
        }
        if (command == "help" || command == "--help")
        {
            PrintUsage();
        }
        else if (command == "--version" || command == "version" ||
                 (command == "--" && arguments.size() == 2 && arguments[1] == "version"))
        {
            if (command != "--" && arguments.size() != 1)
            {
                throw std::runtime_error("Usage: cbase --version");
            }
            PrintVersion();
        }
        else if (command == "create" || command == "edit")
        {
            if (arguments.size() != 2)
            {
                throw std::runtime_error("Usage: cbase " + command + " <file.cbase>");
            }
            EditSourceFile(arguments[1], command == "create");
        }
        else if (command == "compile")
        {
            CompileCommand(std::vector<std::string>(arguments.begin() + 1, arguments.end()));
        }
        else if (command == "run")
        {
            const int status =
                RunCommand(std::vector<std::string>(arguments.begin() + 1, arguments.end()));
            std::cout << "Program exited with code " << status << '\n';
        }
        else
        {
            throw std::runtime_error("Unknown CBase command: " + command);
        }
        return true;
    }

    int InteractivePrompt()
    {
        std::cout << "CBase command prompt. Type 'help' for commands; 'exit' to close.\n";
        std::string line;
        while (true)
        {
            std::cout << "CBase> " << std::flush;
            if (!std::getline(std::cin, line))
            {
                return 0;
            }
            try
            {
                if (!DispatchCommand(SplitCommandLine(line)))
                {
                    return 0;
                }
            }
            catch (const std::exception& error)
            {
                std::cerr << "CBase: " << error.what() << '\n';
            }
        }
    }
}

int main(int argc, char* argv[])
{
    if (argc == 1)
    {
        return InteractivePrompt();
    }

    try
    {
        std::vector<std::string> arguments;
        for (int index = 1; index < argc; ++index)
        {
            arguments.emplace_back(argv[index]);
        }
        DispatchCommand(arguments);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "CBase compiler: " << error.what() << '\n';
        return 1;
    }
}
