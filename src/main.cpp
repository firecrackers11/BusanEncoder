#include "EncodeWorker.h"
#include <iostream>
#include <string>

int main() {
    EncodeWorker worker;
    
    if (!worker.initialize()) {
        std::cerr << "Initialization failed" << std::endl;
        return 1;
    }
    
    worker.start();
    
    std::cout << "Commands: start_game, stop_game, start_rec, stop_rec, quit" << std::endl;
    
    std::string input;
    while (std::getline(std::cin, input)) {
        if (input == "start_game") {
            worker.pushCommand({Command::START_GAME});
        } else if (input == "stop_game") {
            worker.pushCommand({Command::STOP_GAME});
        } else if (input == "start_rec") {
            worker.pushCommand({Command::START_RECORDING});
        } else if (input == "stop_rec") {
            worker.pushCommand({Command::STOP_RECORDING});
        } else if (input == "quit") {
            worker.pushCommand({Command::SHUTDOWN});
            break;
        } else {
            std::cout << "Unknown command: " << input << std::endl;
        }
    }
    
    worker.stop();
    
    return 0;
}
