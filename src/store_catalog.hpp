#pragma once
#include "catalog.hpp"
#include <string>
#include <vector>
namespace store {
struct Socials { std::string youtube, telegram; std::string website = "https://www.psxploits.com"; };
bool parse(const std::string&, std::vector<fpkgi::CatalogItem>&, Socials&, std::string&);
std::vector<fpkgi::CatalogItem> demo();
std::vector<fpkgi::CatalogItem> filter(const std::vector<fpkgi::CatalogItem>&, const std::string&, const std::string&);
std::string language_description(const fpkgi::CatalogItem&, int);
}
