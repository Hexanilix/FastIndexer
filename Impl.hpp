#pragma once

#include "fidx_api.hpp"

void searchIndex(const char* pattern, const fidx::Options &options);

void searchIndexRegex(const char* regex, const fidx::Options &options);

void countFiles(const fidx::Options &options);

void countFolders(const fidx::Options &options);

void displayInformation(const fidx::IndexIterator* it);

void probeHeader(const fidx::Options &options);

void findDuplicates(const fidx::Options &options);