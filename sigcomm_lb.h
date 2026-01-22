#ifndef SIGCOMM_LB_H
#define SIGCOMM_LB_H

#include "uec_mp.h"
#include <vector>
#include <random>
#include <set>

class SigcommLoadBalancing : public UecMultipath {
public:
    SigcommLoadBalancing(uint16_t no_of_paths, bool debug);
    
    void processEv(uint16_t path_id, PathFeedback feedback) override;
    uint16_t nextEntropy(uint64_t seq_sent, uint64_t cur_cwnd_in_pkts) override;
    void set_debug_tag(string debug_tag) override;

private:
    uint16_t num_paths;
    std::vector<double> path_score;

    std::set<std::pair<double, uint16_t>> ranked_paths;
    std::vector<uint16_t> healthy_paths;
    std::vector<double> weights;
    
    std::mt19937 rng;
    uint64_t decay_tick = 0;


    int weight_algo;    
    uint64_t decay_interval;
    double decay_amount;
    double penalty_ecn;
    double penalty_nack;
    double hysteresis_threshold;

    void load_env_parameters(bool debug);
    void apply_passive_decay();
    double calculate_weight(double score);
    uint16_t select_path();
    void update_score(uint16_t path_id, double new_score);

    double get_env_double(const char* name, double default_val);
    uint64_t get_env_long(const char* name, uint64_t default_val);
};

#endif