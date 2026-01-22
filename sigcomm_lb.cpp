#include "sigcomm_lb.h"
#include <algorithm>
#include <random>
#include <iostream>
#include <cstdlib>
#include <cmath>

SigcommLoadBalancing::SigcommLoadBalancing(uint16_t no_of_paths, bool debug)
    : UecMultipath(debug), num_paths(no_of_paths) {
    
    load_env_parameters(debug);

    path_score.resize(no_of_paths, 0.0);
    healthy_paths.reserve(no_of_paths);
    weights.reserve(no_of_paths);
    rng.seed(std::random_device{}());

    for (uint16_t i = 0; i < no_of_paths; i++) {
        ranked_paths.insert({0.0, i});
    }

}

void SigcommLoadBalancing::load_env_parameters(bool debug) {

    weight_algo          = get_env_long("SIGCOMM_WEIGHT_ALGO", 0);
    decay_interval       = get_env_long("SIGCOMM_DECAY_INT", 100);
    decay_amount         = get_env_double("SIGCOMM_DECAY_AMT", 0.5);
    penalty_ecn          = get_env_double("SIGCOMM_PENALTY_ECN", 2.0);
    penalty_nack         = get_env_double("SIGCOMM_PENALTY_NACK", 5.0);
    hysteresis_threshold = get_env_double("SIGCOMM_HYSTERESIS", 3.0);

    if (debug) {
        std::cout << "[SigcommLB]" 
                  << "WgtAlgo=" << weight_algo 
                  << " Hyst=" << hysteresis_threshold 
                  << " ECN=" << penalty_ecn << std::endl;
    }
}

void SigcommLoadBalancing::set_debug_tag(string debug_tag) {
    this->_debug_tag = debug_tag;
}


void SigcommLoadBalancing::processEv(uint16_t path_id, PathFeedback feedback) {
    double current = path_score[path_id];
    double updated = current;

    switch(feedback) {
        case PATH_GOOD:
            updated = std::max(0.0, current - 1.0);
            break;
        case PATH_ECN:
            updated = current + penalty_ecn;
            break;
        case PATH_NACK:
        case PATH_TIMEOUT:
            updated = current + penalty_nack;
            break;
    }

    if (updated != current) {
        update_score(path_id, updated);
    }
}

void SigcommLoadBalancing::apply_passive_decay() {
    decay_tick++;
    if (decay_tick >= decay_interval) {
        decay_tick = 0;
        ranked_paths.clear(); 
        for (uint16_t i = 0; i < num_paths; i++) {
            path_score[i] = std::max(0.0, path_score[i] - decay_amount);
            ranked_paths.insert({path_score[i], i});
        }
    }
}

double SigcommLoadBalancing::calculate_weight(double score) {
    switch(weight_algo) {
        case 1:
            return 1.0 / (1.0 + std::exp(-score));
        case 2:
            return 1.0 / ((1.0 + score) * (1.0 + score));
        case 0: 
        default:
            return 1.0 / (1.0 + score);
    }
}

void SigcommLoadBalancing::update_score(uint16_t path_id, double new_score) {
    ranked_paths.erase({path_score[path_id], path_id});
    path_score[path_id] = new_score;
    ranked_paths.insert({new_score, path_id});
}

uint16_t SigcommLoadBalancing::select_path() {
    if (healthy_paths.empty()) {
        return rng() % num_paths;
    }

    std::discrete_distribution<uint16_t> dist(weights.begin(), weights.end());
    return healthy_paths[dist(rng)];
}

uint16_t SigcommLoadBalancing::nextEntropy(uint64_t seq_sent, uint64_t cur_cwnd_in_pkts) {
    apply_passive_decay();

    healthy_paths.clear();
    weights.clear();

    double min_score = ranked_paths.begin()->first;
    double limit = min_score + hysteresis_threshold;

    for (const auto& [score, path_id] : ranked_paths) {
        if (score > limit) {
            break;
        }
        
        healthy_paths.push_back(path_id);
        weights.push_back(calculate_weight(score));
    }

    return select_path();
}

double SigcommLoadBalancing::get_env_double(const char* name, double default_val) {
    const char* val = std::getenv(name);
    return val ? std::stod(val) : default_val;
}

uint64_t SigcommLoadBalancing::get_env_long(const char* name, uint64_t default_val) {
    const char* val = std::getenv(name);
    return val ? std::stoull(val) : default_val;
}