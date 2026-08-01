#pragma once

#include "fidx_api.hpp"

void searchIndex(const char* pattern, fidx::Options options);

void searchIndexRegex(const char* regex, fidx::Options options);

void countFiles(fidx::Options options);

void countFolders(fidx::Options options);

void displayInformation(fidx::IndexIterator* it);

void probeHeader(fidx::Options options);

void findDuplicates(fidx::Options options);