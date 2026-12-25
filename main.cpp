#include <cstddef>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <print>
#include <random>
#include <span>
#include <string>
#include <vector>

enum class FobOpt
{
    eIrreversible,
    eRot13,
    eXor,
};

enum class FobError
{
    eDoesNotExist,
    eEmptyFile,
    eFailedToOpen,
    eFailedToRead,
    eFailedToWrite,
    eInternalStateFailure,
    eInvalidFile,
    eIsDirectory,
    eNoInputFile,
    eNoOutputFile,
    eUnknownOption,
};

struct FobParams
{
    std::string input_filename;
    std::string output_filename;
    FobOpt algorithm {FobOpt::eXor};
    bool write_to_stdout {true};
    bool eof_reached {false};
};

auto get_error_message(const FobError& err) -> std::string
{
    switch (err)
    {
        case FobError::eDoesNotExist:
            return std::string{"File does not exist."};
        case FobError::eInvalidFile:
            return std::string{"File is not a regular file, or the name is not valid."};
        case FobError::eFailedToRead:
            return std::string{"Failed to read from file."};
        case FobError::eFailedToWrite:
            return std::string{"Failed to write to file."};
        case FobError::eEmptyFile:
            return std::string{"Cannot obfuscate an empty file."};
        case FobError::eFailedToOpen:
            return std::string{"Failed to open file."};
        case FobError::eInternalStateFailure:
            return std::string{"Internal state failure."};
        case FobError::eIsDirectory:
            return std::string{"Input file is a directory."};
        case FobError::eNoOutputFile:
            return std::string{"Output filename not specified after -o option."};
        case FobError::eNoInputFile:
            return std::string{"Input filename not specified."};
        case FobError::eUnknownOption:
            return std::string{"Unknown option passed in the cli."};
        default:
            return std::string{"Unexpected error occurred."};
    }
}

auto parse_cli(std::span<char*> arguments) -> std::expected<FobParams, FobError>
{
    FobParams fp {};
    for (size_t i {1}; i < arguments.size(); i++)
    {
        std::string argument {arguments[i]};
        if (argument.starts_with("-"))
        {
            if (argument == "--irreversible")
            {
                fp.algorithm = FobOpt::eIrreversible;
            }
            else if (argument == "--rot13")
            {
                fp.algorithm = FobOpt::eRot13;
            }
            else if (argument == "-o")
            {
                if (i + 1 == arguments.size())
                {
                    return std::unexpected{FobError::eNoOutputFile};
                }
                fp.output_filename = arguments[++i];
                if (fp.output_filename.starts_with("-"))
                {
                    std::cerr << "output filename cannot start with \"-\"\n";
                    return std::unexpected{FobError::eInvalidFile};
                }
                fp.write_to_stdout = false;
            }
            else
            {
                std::cerr << "invalid option " << argument << " passed\n";
                return std::unexpected{FobError::eUnknownOption};
            }
        }
        else
        {
            fp.input_filename = arguments[i];
        }
    }

    if (fp.input_filename.empty())
    {
        return std::unexpected{FobError::eNoInputFile};
    }

    return fp;
}

auto inspect_file(std::string_view file) -> std::expected<std::ifstream, FobError>
{
    namespace fs = std::filesystem;

    if (!fs::exists(file))
    {
        return std::unexpected{FobError::eDoesNotExist};
    }

    if (fs::is_directory(file))
    {
        return std::unexpected{FobError::eIsDirectory};
    }

    if (!fs::is_regular_file(file))
    {
        return std::unexpected{FobError::eInvalidFile};
    }

    if (fs::is_empty(file))
    {
        return std::unexpected{FobError::eEmptyFile};
    }

    std::ifstream f {std::string{file}, std::ios::binary};

    if (!f.is_open())
    {
        return std::unexpected{FobError::eFailedToOpen};
    }

    return f;
}

auto init_obfuscation(std::string_view filename) -> std::expected<std::vector<char>, FobError>
{
    auto inspect_file_result {inspect_file(filename)};
    if (!inspect_file_result.has_value())
    {
        return std::unexpected{inspect_file_result.error()};
    }

    std::ifstream& f {inspect_file_result.value()};
    constexpr size_t read_size {5000};
    std::vector<char> file_data (read_size);

    f.read(file_data.data(), static_cast<std::streamsize>(file_data.size()));
    if (f.gcount() != file_data.size())
    {
        std::cerr << "partial file read\n";
        return std::unexpected{FobError::eInternalStateFailure};
    }

    f.close();
    if (f.fail())
    {
        std::cerr << "close() failed\n";
        return std::unexpected{FobError::eInternalStateFailure};
    }

    std::cerr << std::format("file size: {}\n", file_data.size());

    return file_data;
}

auto obfs_xor(const std::vector<char>& data) -> std::string
{
    std::string obfs_data;
    constexpr int mask {19700101};
    for (const unsigned char& c : data)
    {
        obfs_data += (c ^ mask % 128);
    }
    return obfs_data;
}

auto obfs_rot13(const std::vector<char>& data) -> std::string
{
    std::string obfs_data;
    unsigned char rotated;
    for (auto& c : data)
    {
        rotated = c;
        if (!std::isalpha(c))
        {
            obfs_data += c;
            continue;
        }
        if ((c >= 'a' && c <= 'm') || (c >= 'A' && c <= 'M'))
        {
            rotated = c + 13;
        }
        if ((c >= 'n' && c <= 'z') || (c >= 'N' && c <= 'Z'))
        {
            rotated = c - 13;
        }
        obfs_data += rotated;
    }
    return obfs_data;
}

auto get_random_ascii_decid(std::seed_seq& seed, char c) -> char
{
    static std::mt19937 engine {seed};
    std::uniform_int_distribution generator {0, static_cast<int>(c)};
    int res {generator(engine)};
    if (res < 0) return 0;
    return static_cast<char>(res);
}

auto obfs_irreversible(const std::vector<char>& data) -> std::string
{
    std::random_device rd {};
    std::seed_seq seed {
        rd(), rd(), rd(), rd(), rd(), rd(), rd(), rd()
    };

    std::string obfs_data;
    for (auto& c : data)
    {
        obfs_data += get_random_ascii_decid(seed, c);
    }
    return obfs_data;
}

auto obfuscate_file_data(FobParams&& fob, std::vector<char>&& data) -> void
{
    std::string obfuscated_data;
    switch (fob.algorithm)
    {
        case FobOpt::eIrreversible:
            std::cerr << "Algorithm: eIrreversible\n";
            obfuscated_data = obfs_irreversible(data);
            break;
        case FobOpt::eRot13:
            std::cerr << "Algorithm: eRot13\n";
            obfuscated_data = obfs_rot13(data);
            break;
        default:
            std::cerr << "Algorithm: eXor\n";
            obfuscated_data = obfs_xor(data);
    }

    if (fob.write_to_stdout)
    {
        std::cout << obfuscated_data;
    }
    else
    {
        std::ofstream write_to_file {fob.output_filename, std::ios::binary};
        write_to_file << obfuscated_data;
    }
}

auto help() -> void
{
    std::println("fob: file obfuscator program");
    std::println("Syntax:\n\tfob [OPTIONS] [INPUT FILE] -o [OUTPUT FILE]");
    std::println("Example:\n\tfob --rot13 file.txt -o file-rot13.txt");
    std::println("By default, fob writes to stdout, and uses XOR operation to obfuscate the bytes with a secret mask.");
    std::println("OPTIONS:");
    std::println("\t-o [file]:\n\t\toutput to file [file]");
    std::println("\t--rot13:\n\t\tuse the rot13 algorithm to obfuscate data");
    std::println("\t--irreversible:\n\t\tobfuscate the data in an irreversible manner (WARNING: as the name suggests, the data is not recoverable)");
    std::println("\t-h, --help:\n\t\tprint this help message and exit");
}

auto main(int argc, char** argv) -> int
{
    if (argc < 2)
    {
        std::cerr << "usage: ./fob [input file].\n";
        return 1;
    }

    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)
    {
        help();
        return 0;
    }

    FobParams fob;
    auto parse_result {parse_cli(std::span{argv, static_cast<size_t>(argc)})};
    if (!parse_result.has_value())
    {
        std::cerr << "fob: " << get_error_message(parse_result.error()) << '\n';
        return 1;
    }
    fob = parse_result.value();

    auto init_obfuscation_result {init_obfuscation(fob.input_filename)};
    if (!init_obfuscation_result.has_value())
    {
        std::cerr << "fob: " << get_error_message(init_obfuscation_result.error()) << '\n';
        return 1;
    }

    obfuscate_file_data(std::move(fob), std::move(init_obfuscation_result.value()));
    return 0;
}
