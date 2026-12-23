#include "app/application.hpp"
#include "storage/storage.hpp"

#include <iostream>

int main(int argc, char* argv[]) {
    return cpl::food::runApplication(std::cin, std::cout, std::cerr, argc > 0 ? argv[0] : "", {});
}
