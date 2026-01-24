# Load Balancer

## Description

Weighted Stochastic Load Balancer for Datacenter Networks.

## Implementation

The load balancer uses a weighted stochastic approach to distribute network traffic across multiple paths in a datacenter network.
Each path is assigned a score based on the `feedback` received by the switch.

```cpp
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
```

The paths with the lowest scores are then selected as candidates for the next packet forwarding. In order
to find these minimum score paths efficiently, a red-black tree is used (std::set).

```cpp
class SigcommLoadBalancing : public UecMultipath {
    // ... other members and methods ...
private:
    std::set<std::pair<double, uint16_t>> ranked_paths;
    // ... other members and methods ...
}
```

We then iterate over the paths in the red-black tree, selecting those within a certain threshold of the minimum score.

```cpp
uint16_t SigcommLoadBalancing::nextEntropy(uint64_t seq_sent, uint64_t cur_cwnd_in_pkts) {
    // rest of the method...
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
```

In order to select a path from the healthy paths, we use weighted random selection based on the calculated weights. The weights are calculated by a function, specified by the `SIGCOMM_WEIGHT_ALGO` environment variable.

```cpp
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
```

The selected path is then randomly chosen by a normal discrete distribution weighted by the calculated weights.

```cpp
uint16_t SigcommLoadBalancing::select_path() {
    if (healthy_paths.empty()) {
        return rng() % num_paths;
    }

    std::discrete_distribution<uint16_t> dist(weights.begin(), weights.end());
    return healthy_paths[dist(rng)];
}
```

In order to ensure that bad paths are eventually reconsidered, after a certain packet count,
the scores of all paths are decayed towards zero.

```cpp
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
```

## Configuration

The load balancer can be configured using the following environment variables, for a fine-tuned performance:

```cpp
weight_algo          = get_env_long("SIGCOMM_WEIGHT_ALGO", 0);
decay_interval       = get_env_long("SIGCOMM_DECAY_INT", 100);
decay_amount         = get_env_double("SIGCOMM_DECAY_AMT", 0.5);
penalty_ecn          = get_env_double("SIGCOMM_PENALTY_ECN", 2.0);
penalty_nack         = get_env_double("SIGCOMM_PENALTY_NACK", 5.0);
hysteresis_threshold = get_env_double("SIGCOMM_HYSTERESIS", 3.0);
```

## Results

<ul>
    <li>Leaf Spine</li>
    <li>1024 nodes, 128 paths</li>
    <li>0 failures</li>
</ul>

![Leaf Spine](https://i.imgflip.com/ai8uos.jpg)

<ul>
    <li>Fat Tree</li>
    <li>1024 nodes, 128 paths</li>
    <li>0 failures</li>
</ul>

![Fat Tree](https://i.imgflip.com/ai8upu.jpg)

<ul>
    <li>Leaf Spine</li>
    <li>1024 nodes, 128 paths</li>
    <li>4 failures</li>
</ul>

![Leaf Spine 4 failures](https://i.imgflip.com/ai8uct.jpg)

<ul>
    <li>Fat Tree</li>
    <li>1024 nodes, 128 paths</li>
    <li>4 failures</li>
</ul>

![Fat Tree 4 failures](https://i.imgflip.com/ai8u4d.jpg)

<ul>
    <li>Leaf Spine</li>
    <li>1024 nodes, 128 paths</li>
    <li>4 oversubscription</li>
</ul>

![Leaf Spine 4 oversubscription](https://i.imgflip.com/ai8ugg.jpg)

<ul>
    <li>Fat Tree</li>
    <li>1024 nodes, 128 paths</li>
    <li>4 oversubscription</li>
</ul>

![Fat Tree 4 oversubscription](https://i.imgflip.com/ai8u7z.jpg)

<ul>
    <li>Leaf Spine</li>
    <li>1024 nodes, 128 paths</li>
    <li>4 failures</li>
    <li>4 oversubscription</li>
</ul>

![Leaf Spine 4 failures, 4 oversubscription](https://i.imgflip.com/ai8ue8.jpg)

<ul>
    <li>Fat Tree</li>
    <li>1024 nodes, 128 paths</li>
    <li>4 failures</li>
    <li>4 oversubscription</li>
</ul>

![Fat Tree 4 failures, 4 oversubscription](https://i.imgflip.com/ai8u5z.jpg)
