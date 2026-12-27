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
    eBadCount,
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
    eSameIOFile,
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
        case FobError::eBadCount:
            return std::string{"Invalid count of data was read."};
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
        case FobError::eSameIOFile:
            return std::string{"Input filename cannot be same as output filename."};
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
            if (fp.input_filename.empty())
            {
                fp.input_filename = arguments[i];
            }
        }
    }

    if (fp.input_filename.empty())
    {
        return std::unexpected{FobError::eNoInputFile};
    }

    if (!fp.output_filename.empty() && fp.input_filename == fp.output_filename)
    {
        return std::unexpected{FobError::eSameIOFile};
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

auto obfs_xor(std::span<const char> data) -> std::expected<std::string, FobError>
{
    std::string obfs_data;
    obfs_data.reserve(data.size());
    constexpr int mask {19700101};
    for (size_t i {}; i < data.size(); i++)
    {
        obfs_data += (static_cast<unsigned char>(data[i]) ^ mask % 128);
    }
    return obfs_data;
}

auto obfs_rot13(std::span<const char> data) -> std::expected<std::string, FobError>
{
    std::string obfs_data;
    obfs_data.reserve(data.size());
    unsigned char c;
    for (size_t i {}; i < data.size(); i++)
    {
        c = static_cast<unsigned char>(data[i]);
        if (!std::isalpha(c))
        {
            obfs_data += c;
            continue;
        }
        if ((c >= 'a' && c <= 'm') || (c >= 'A' && c <= 'M'))
        {
            c = c + 13;
        }
        if ((c >= 'n' && c <= 'z') || (c >= 'N' && c <= 'Z'))
        {
            c = c - 13;
        }
        obfs_data += c;
    }
    return obfs_data;
}

auto get_random_ascii(unsigned char c) -> char
{
    static std::mt19937 engine {std::random_device{}()};
    unsigned int min {32}, max {static_cast<unsigned int>(c)};
    if (max < 32) max = 127;
    std::uniform_int_distribution<unsigned int> generator {min, max};
    unsigned int res {generator(engine)};
    return static_cast<char>(res);
}

auto obfs_irreversible(std::span<const char> data) -> std::expected<std::string, FobError>
{
    std::string obfs_data;
    obfs_data.reserve(data.size());
    for (size_t i {}; i < data.size(); i++)
    {
        unsigned char c = data[i];
        obfs_data += get_random_ascii(c);
    }
    return obfs_data;
}

using ObfsAlgoFunc = std::expected<std::string, FobError> (*)(std::span<const char> data);

auto init_obfuscation(FobParams&& fob) -> std::expected<void, FobError>
{
    auto inspect_file_result {inspect_file(fob.input_filename)};
    if (!inspect_file_result.has_value())
    {
        return std::unexpected{inspect_file_result.error()};
    }

    std::ifstream& f {inspect_file_result.value()};
    constexpr size_t read_size {5000};
    ObfsAlgoFunc obfs_algo {};

    switch (fob.algorithm)
    {
        case FobOpt::eIrreversible:
            obfs_algo = obfs_irreversible;
            break;
        case FobOpt::eRot13:
            obfs_algo = obfs_rot13;
            break;
        default:
            obfs_algo = obfs_xor;
    }

    std::ofstream output_file {fob.output_filename, std::ios::trunc | std::ios::binary};
    std::ostream& write_to_output {(fob.write_to_stdout ? std::cout : output_file)};

    std::vector<char> file_data (read_size);
    while (true)
    {
        f.read(file_data.data(), static_cast<std::streamsize>(file_data.size()));
        const auto bytes_read {f.gcount()};
        std::cerr << "bytes read: " << bytes_read << '\n';

        // if eofbit is set, write the remaining data in the buffer before exiting
        if (f.eof())
        {
            auto obfuscation_result = obfs_algo(std::span{file_data.data(), static_cast<size_t>(bytes_read)});
            if (!obfuscation_result)
            {
                return std::unexpected{obfuscation_result.error()};
            }
            const auto& result {obfuscation_result.value()};
            write_to_output.write(result.data(), static_cast<std::streamsize>(result.size()));
            if (!write_to_output)
            {
                return std::unexpected{FobError::eFailedToWrite};
            }
            break;
        }

        // if failbit or badbit is set, exit
        if (f.fail() || f.bad())
        {
            return std::unexpected{FobError::eFailedToRead};
        }

        // write bytes to output
        if (bytes_read > 0)
        {
            auto obfuscation_result = obfs_algo(std::span{file_data.data(), static_cast<size_t>(bytes_read)});
            if (!obfuscation_result)
            {
                return std::unexpected{obfuscation_result.error()};
            }
            const auto& result {obfuscation_result.value()};
            write_to_output.write(result.data(), static_cast<std::streamsize>(result.size()));
            if (!write_to_output)
            {
                return std::unexpected{FobError::eFailedToWrite};
            }
        }
    }

    return {};
}

auto help() -> void
{
    constexpr const char* help_msg {
        "fob: file obfuscator program\n"
            "Syntax:\n\tfob [OPTIONS] [INPUT FILE] -o [OUTPUT FILE]\n"
            "Example:\n\tfob --rot13 file.txt -o file-rot13.txt\n"
            "By default, fob writes to stdout, and uses XOR operation to obfuscate the bytes with a secret mask.\n"
            "OPTIONS:\n"
            "\t-o [file]:\n\t\toutput to file [file]\n"
            "\t--rot13:\n\t\tuse the rot13 algorithm to obfuscate data\n"
            "\t--irreversible:\n\t\tobfuscate the data in an irreversible manner "
            "(WARNING: as the name suggests, the data is not recoverable)\n"
            "\t-h, --help:\n\t\tprint this help message and exit"
    };
    std::println("{}", help_msg);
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

    auto init_obfuscation_result {init_obfuscation(std::move(fob))};
    if (!init_obfuscation_result.has_value())
    {
        std::cerr << "fob: " << get_error_message(init_obfuscation_result.error()) << '\n';
        return 1;
    }

    return 0;
}
