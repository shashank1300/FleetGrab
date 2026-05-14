#include <iostream>
#include <filesystem>
#include "network_server.h"

int main() {
    try {
        std::cout << "Starting FleetLog Edge Ingestion Engine...\n";
        
        std::filesystem::create_directories("../data");
        
        NetworkServer server(8080, "../data/live_ingestion.bin");
        server.run();

    } catch (const std::exception& e) {
        std::cerr << "Fatal Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
