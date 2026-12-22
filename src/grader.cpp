// cpu_grade: run every student submission against an assignment's tests and
// write a points table. See docs/autograder.md for the assignment format.
#include "core/assembly/assembler.hpp"
#include "core/assignment_lock.hpp"
#include "core/cpu.hpp"
#include "core/wide_int.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string read_text_file(const fs::path &path) {
    std::ifstream file(path);
    if (!file)
        throw std::runtime_error("Cannot open " + path.string());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Assignment values may be JSON numbers or strings like "0x2A" / "0b101".
word_t to_word(const nlohmann::json &value) {
    if (value.is_number_unsigned() || value.is_number_integer())
        return static_cast<word_t>(value.get<uint64_t>());
    if (value.is_string())
        return parse_word(value.get<std::string>());
    throw std::runtime_error("Expected a number or numeric string, got " + value.dump());
}

std::string hex(word_t value) {
    std::string digits = word_to_hex_string(value, 128);
    digits.erase(0, std::min(digits.find_first_not_of('0'), digits.size() - 1));
    return "0x" + digits;
}

struct TestResult {
    std::string name;
    double points = 0;
    double max_points = 0;
    bool passed = false;
    long long cycles = -1;
    std::string message;
};

// Runs one test; any simulator error (bad opcode, memory fault, missing
// register) fails the test with that message instead of stopping grading.
TestResult run_test(Config &config, const std::vector<uint8_t> &code,
                    const nlohmann::json &test, int default_max_uops) {
    TestResult result;
    result.name = test.value("name", "test");
    result.max_points = test.value("points", 1.0);
    try {
        CPU cpu(config);
        cpu.load_program(code);
        cpu.reset();
        // items() borrows the JSON object. Keep it alive explicitly on
        // compilers that do not extend every temporary in a range-for.
        const auto initial_registers = test.value("registers", nlohmann::json::object());
        const auto initial_memory = test.value("memory", nlohmann::json::object());
        for (const auto &[name, value] : initial_registers.items())
            cpu.get_registers().write(name, to_word(value));
        for (const auto &[address, bytes] : initial_memory.items()) {
            word_t addr = parse_word(address);
            for (const auto &byte : bytes)
                cpu.get_memory().write(addr++, to_word(byte), 8);
        }

        const int max_uops = test.value("max_uops", default_max_uops);
        int uops = 0;
        while (!cpu.is_halted() && uops < max_uops) {
            cpu.step_uop();
            ++uops;
        }
        result.cycles = cpu.get_executor().get_total_cycles();
        if (!cpu.is_halted())
            throw std::runtime_error("did not halt within " + std::to_string(max_uops) +
                                     " steps (infinite loop?)");

        const auto expect = test.value("expect", nlohmann::json::object());
        const auto expected_registers = expect.value("registers", nlohmann::json::object());
        const auto expected_memory = expect.value("memory", nlohmann::json::object());
        for (const auto &[name, value] : expected_registers.items()) {
            const word_t actual = cpu.get_registers().read(name);
            if (actual != to_word(value))
                throw std::runtime_error(name + " = " + hex(actual) + ", expected " +
                                         hex(to_word(value)));
        }
        for (const auto &[address, bytes] : expected_memory.items()) {
            word_t addr = parse_word(address);
            for (const auto &byte : bytes) {
                const word_t actual = cpu.get_memory().peek(addr);
                if (actual != to_word(byte))
                    throw std::runtime_error("memory[" + hex(addr) + "] = " + hex(actual) +
                                             ", expected " + hex(to_word(byte)));
                ++addr;
            }
        }
        if (test.contains("max_cycles") && result.cycles > test["max_cycles"].get<long long>())
            throw std::runtime_error("correct, but took " + std::to_string(result.cycles) +
                                     " cycles (limit " + test["max_cycles"].dump() + ")");

        result.passed = true;
        result.points = result.max_points;
        result.message = "ok";
    } catch (const std::exception &error) {
        result.message = error.what();
    }
    return result;
}

std::string csv(const std::string &field) {
    if (field.find_first_of(",\"\n") == std::string::npos)
        return field;
    std::string quoted = "\"";
    for (char c : field)
        quoted += (c == '"') ? std::string("\"\"") : std::string(1, c);
    return quoted + "\"";
}

std::string number(double value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

} // namespace

int main(int argc, char **argv) {
    try {
        if (argc < 3 || argc > 5 || (argc > 3 && std::string(argv[3]) != "--out") ||
            argc == 4)
            throw std::runtime_error(
                "Usage: cpu_grade <assignment.json> <submissions_dir> [--out grades.csv]\n"
                "  submissions_dir holds one folder per student, or is itself one "
                "submission.");

        const fs::path assignment_path = argv[1];
        const fs::path submissions = argv[2];
        const nlohmann::json assignment =
            nlohmann::json::parse(read_text_file(assignment_path));
        const fs::path base = assignment_path.parent_path();

        const auto submission = assignment.value("submission", nlohmann::json::object());
        const std::string program_file = submission.value("program", "solution.asm");
        const std::string config_file = submission.value("config", "cpu.json");
        const int max_uops = assignment.value("max_uops", 10000);
        const auto &tests = assignment.at("tests");
        if (!tests.is_array() || tests.empty())
            throw std::runtime_error("Assignment needs a non-empty \"tests\" array");
        double max_total = 0;
        for (const auto &test : tests)
            max_total += test.value("points", 1.0);

        // Fixed CPU from the teacher, or each student hands in their own.
        std::optional<fs::path> fixed_config;
        if (assignment.contains("config"))
            fixed_config = base / assignment["config"].get<std::string>();
        // Fixed test program from the teacher (students then hand in a CPU).
        std::optional<fs::path> fixed_program;
        if (assignment.contains("program"))
            fixed_program = base / assignment["program"].get<std::string>();
        // Template with an assignment_lock: student CPUs may differ from it
        // only in the parts it marks editable.
        std::optional<nlohmann::json> lock_template;
        if (assignment.contains("template"))
            lock_template = nlohmann::json::parse(
                read_text_file(base / assignment["template"].get<std::string>()));
        if (fixed_config && fixed_program)
            throw std::runtime_error(
                "Set \"config\" or \"program\", not both: nothing would be left to submit");

        std::vector<fs::path> students;
        const std::string marker = fixed_program ? config_file : program_file;
        if (fs::exists(submissions / marker)) {
            students.push_back(submissions);
        } else {
            for (const auto &entry : fs::directory_iterator(submissions))
                if (entry.is_directory())
                    students.push_back(entry.path());
            std::sort(students.begin(), students.end());
        }
        if (students.empty())
            throw std::runtime_error("No submissions found in " + submissions.string());

        std::ostringstream table;
        table << "student,test,points,max_points,passed,cycles,message\n";
        std::cout << assignment.value("title", assignment_path.stem().string()) << "\n";
        for (const auto &student : students) {
            const std::string name = student.filename().string();
            std::vector<TestResult> results;
            try {
                const fs::path config_path = fixed_config ? *fixed_config : student / config_file;
                const nlohmann::json config_json =
                    nlohmann::json::parse(read_text_file(config_path));
                if (lock_template && !fixed_config) {
                    const auto changed = AssignmentLock::locked_changes(*lock_template, config_json, 5);
                    if (!changed.empty()) {
                        std::string list;
                        for (const auto &path : changed)
                            list += (list.empty() ? "" : ", ") + path;
                        throw std::runtime_error("changed a locked part of the CPU: " + list);
                    }
                }
                Config config = Config::from_json(config_json);
                if (!config.validate())
                    throw std::runtime_error("invalid CPU configuration: " + config.get_error());
                Assembler assembler(config);
                const auto code = assembler.assemble(
                    read_text_file(fixed_program ? *fixed_program : student / program_file));
                for (const auto &test : tests)
                    results.push_back(run_test(config, code, test, max_uops));
            } catch (const std::exception &error) {
                // Missing file, bad config or assembly error: every test fails.
                results.clear();
                for (const auto &test : tests)
                    results.push_back({test.value("name", "test"), 0,
                                       test.value("points", 1.0), false, -1, error.what()});
            }

            double total = 0;
            for (const auto &r : results) {
                total += r.points;
                table << csv(name) << ',' << csv(r.name) << ',' << number(r.points) << ','
                      << number(r.max_points) << ',' << (r.passed ? "yes" : "no") << ','
                      << r.cycles << ',' << csv(r.message) << '\n';
            }
            std::cout << "  " << name << ": " << number(total) << " / " << number(max_total)
                      << '\n';
            for (const auto &r : results)
                if (!r.passed)
                    std::cout << "    - " << r.name << ": " << r.message << '\n';
        }

        if (argc == 5) {
            std::ofstream out(argv[4]);
            if (!out)
                throw std::runtime_error(std::string("Cannot write ") + argv[4]);
            out << table.str();
        } else {
            std::cout << '\n' << table.str();
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "cpu_grade: " << error.what() << '\n';
        return 2;
    }
}
