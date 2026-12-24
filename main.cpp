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

enum class FobEnum
{
    eDoesNotExist,
    eEmptyFile,
    eFailedToOpen,
    eFailedToRead,
    eInvalidFile,
    eIrreversible,
    eIsDirectory,
    eNoInputFile,
    eNoOutputFile,
    eRot13,
    eUnknownOption,
    eXor,
};

struct FobParams
{
    std::string input_filename;
    std::string output_filename;
    FobEnum algorithm {FobEnum::eXor};
    bool write_to_stdout {true};
};

auto get_error_message(const FobEnum& err) -> std::string
{
    switch (err)
    {
        case FobEnum::eDoesNotExist:
            return std::string{"File does not exist."};
        case FobEnum::eInvalidFile:
            return std::string{"File is not a regular file, or the name is not valid."};
        case FobEnum::eFailedToRead:
            return std::string{"Failed to read from file."};
        case FobEnum::eEmptyFile:
            return std::string{"Cannot obfuscate an empty file."};
        case FobEnum::eFailedToOpen:
            return std::string{"Failed to open file."};
        case FobEnum::eIsDirectory:
            return std::string{"Input file is a directory."};
        case FobEnum::eNoOutputFile:
            return std::string{"Output filename not specified after -o option."};
        case FobEnum::eNoInputFile:
            return std::string{"Input filename not specified."};
        case FobEnum::eUnknownOption:
            return std::string{"Unknown option passed in the cli."};
        default:
            return std::string{"Unexpected error occurred."};
    }
}

auto parse_cli(std::span<char*> arguments) -> std::expected<FobParams, FobEnum>
{
    FobParams fp {};
    for (size_t i {1}; i < arguments.size(); i++)
    {
        std::string argument {arguments[i]};
        if (argument.starts_with("-"))
        {
            if (argument == "--irreversible")
            {
                fp.algorithm = FobEnum::eIrreversible;
            }
            else if (argument == "--rot13")
            {
                fp.algorithm = FobEnum::eRot13;
            }
            else if (argument == "-o")
            {
                if (i + 1 == arguments.size())
                {
                    return std::unexpected{FobEnum::eNoOutputFile};
                }
                fp.output_filename = arguments[++i];
                if (fp.output_filename.starts_with("-"))
                {
                    std::cerr << "output filename cannot start with \"-\"\n";
                    return std::unexpected{FobEnum::eInvalidFile};
                }
                fp.write_to_stdout = false;
            }
            else
            {
                std::cerr << "invalid option " << argument << " passed\n";
                return std::unexpected{FobEnum::eUnknownOption};
            }
        }
        else
        {
            fp.input_filename = arguments[i];
        }
    }

    if (fp.input_filename.empty())
    {
        return std::unexpected{FobEnum::eNoInputFile};
    }

    return fp;
}

auto inspect_file(std::string_view file) -> std::optional<FobEnum>
{
    namespace fs = std::filesystem;

    if (!fs::exists(file))
    {
        return FobEnum::eDoesNotExist;
    }

    if (fs::is_directory(file))
    {
        return FobEnum::eIsDirectory;
    }

    if (!fs::is_regular_file(file))
    {
        return FobEnum::eInvalidFile;
    }

    if (fs::is_empty(file))
    {
        return FobEnum::eEmptyFile;
    }

    return std::nullopt;
}

auto load_file_data(std::string_view filename) -> std::expected<std::vector<char>, FobEnum>
{
    std::optional<FobEnum> inspect_file_err {inspect_file(filename)};
    if (inspect_file_err.has_value())
    {
        return std::unexpected{inspect_file_err.value()};
    }

    std::ifstream f {filename.data(), std::ios::ate};

    if (!f.is_open())
    {
        return std::unexpected{FobEnum::eFailedToOpen};
    }

    std::vector<char> file_data (f.tellg());
    f.seekg(0, std::ios::beg);
    f.read(file_data.data(), static_cast<std::streamsize>(file_data.size()));
    f.close();

    std::cerr << std::format("file size: {}\n", file_data.size());

    return file_data;
}

auto obfs_xor(const std::vector<char>& data) -> std::string
{
    std::string obfs_data;
    int mask {19700101};
    for (auto& c : data)
    {
        obfs_data += (c ^ mask % 128);
    }
    return obfs_data;
}

auto obfs_rot13(const std::vector<char>& data) -> std::string
{
    std::string obfs_data;
    char rotated;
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

auto get_random_ascii_decid(char c) -> char
{
    std::random_device rd {};
    std::seed_seq seed {
        rd(), rd(), rd(), rd(), rd(), rd(), rd(), rd()
    };
    static std::mt19937 engine {seed};
    std::uniform_int_distribution generator {0, static_cast<int>(c)};
    int res {generator(engine)};
    if (res < 0) return 0;
    return static_cast<char>(res);
}

auto obfs_irreversible(const std::vector<char>& data) -> std::string
{
    std::string obfs_data;
    for (auto& c : data)
    {
        obfs_data += get_random_ascii_decid(c);
    }
    return obfs_data;
}

auto obfuscate_file_data(FobParams&& fob, std::vector<char>&& data) -> void
{
    std::string obfuscated_data;
    switch (fob.algorithm)
    {
        case FobEnum::eIrreversible:
            std::cerr << "Algorithm: eIrreversible\n";
            obfuscated_data = obfs_irreversible(data);
            break;
        case FobEnum::eRot13:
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

    auto load_file_data_result {load_file_data(fob.input_filename)};
    if (!load_file_data_result.has_value())
    {
        std::cerr << "fob: " << get_error_message(load_file_data_result.error()) << '\n';
        return 1;
    }

    obfuscate_file_data(std::move(fob), std::move(load_file_data_result.value()));
    return 0;
}
