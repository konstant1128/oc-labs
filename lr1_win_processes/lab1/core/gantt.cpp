#include "gantt.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <stdexcept>

std::vector<Job> parse_jobs_file(const std::wstring& path) {
    std::vector<Job> jobs;
    std::wifstream file(path.c_str());
    if (!file.is_open()) throw std::runtime_error("Cannot open jobs.txt");
    
    std::wstring line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == L'#') continue;
        
        std::wistringstream iss(line);
        Job job;
        iss >> job.name;
        
        std::wstring type;
        DWORD ms;
        while (iss >> type >> ms) {
            job.phases.push_back({type, ms});
        }
        jobs.push_back(job);
    }
    return jobs;
}