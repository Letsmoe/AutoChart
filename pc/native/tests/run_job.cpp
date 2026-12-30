// Runs one job of the library: run_job <kind> <file with the request>. Prints the answer.
#include "library_client.hpp"

#include <fstream>
#include <iostream>

int main(int argumentCount, char** arguments) {
    if (argumentCount != 3) {
        std::cerr << "usage: run_job <kind> <file with the request>\n";
        return 2;
    }
    std::ifstream file(arguments[2]);
    const client::Ending ending = client::runJob(arguments[1], client::Json::parse(file));
    std::cout << ending.result << "\n";
    return static_cast<int>(ending.state != AUTOCHART_JOB_SUCCEEDED);
}
