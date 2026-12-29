#include "util/bm25_index.hpp"
#include "util/input_guards.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <thread>
#include <cctype>
#include <cmath>
#include <unordered_set>

namespace {

constexpr char32_t kCjkBlocks[][2] = {{0x3400, 0x4DBF},
                                      {0x4E00, 0x9FFF},
                                      {0xF900, 0xFAFF}};

bool is_cjk_codepoint(char32_t cp) {
  for (const auto &block : kCjkBlocks) {
    if (cp >= block[0] && cp <= block[1]) {
      return true;
    }
  }
  return false;
}

size_t utf8_sequence_length(const std::string &text, size_t pos) {
  const unsigned char lead = static_cast<unsigned char>(text[pos]);
  size_t len = 0;
  if (lead >= 0xC2 && lead <= 0xDF) {
    len = 2;
  } else if (lead >= 0xE0 && lead <= 0xEF) {
    len = 3;
  } else if (lead >= 0xF0 && lead <= 0xF4) {
    len = 4;
  }
  if (len == 0 || pos + len > text.size()) {
    return 0;
  }
  unsigned char min_second = 0x80;
  unsigned char max_second = 0xBF;
  if (lead == 0xE0) {
    min_second = 0xA0;
  } else if (lead == 0xED) {
    max_second = 0x9F;
  } else if (lead == 0xF0) {
    min_second = 0x90;
  } else if (lead == 0xF4) {
    max_second = 0x8F;
  }
  const unsigned char second = static_cast<unsigned char>(text[pos + 1]);
  if (second < min_second || second > max_second) {
    return 0;
  }
  for (size_t i = 1; i < len; ++i) {
    if ((static_cast<unsigned char>(text[pos + i]) & 0xC0) != 0x80) {
      return 0;
    }
  }
  return len;
}

char32_t decode_utf8_codepoint(const std::string &text, size_t pos,
                               size_t len) {
  static constexpr unsigned char kLeadMasks[] = {0x00, 0x7F, 0x1F, 0x0F, 0x07};
  char32_t cp = static_cast<unsigned char>(text[pos]) & kLeadMasks[len];
  for (size_t i = 1; i < len; ++i) {
    cp = (cp << 6) | (static_cast<unsigned char>(text[pos + i]) & 0x3F);
  }
  return cp;
}

std::string compact_for_search(const std::string &source) {
  std::string out;
  size_t i = 0;
  while (i < source.size()) {
    const unsigned char c = static_cast<unsigned char>(source[i]);
    if (c < 0x80) {
      if (std::isalnum(c)) {
        out.push_back(game_develop_autopilot::util::ascii_tolower(static_cast<char>(c)));
      }
      ++i;
      continue;
    }
    const size_t len = utf8_sequence_length(source, i);
    if (len > 0 &&
        is_cjk_codepoint(decode_utf8_codepoint(source, i, len))) {
      out.append(source, i, len);
    }
    i += len > 0 ? len : 1;
  }
  return out;
}
constexpr std::array<bool, 256> make_ascii_alnum_table() {
  std::array<bool, 256> table{};
  for (int i = 0; i < 256; ++i) {
    table[i] = (i >= '0' && i <= '9') || (i >= 'a' && i <= 'z') ||
               (i >= 'A' && i <= 'Z');
  }
  return table;
}

constexpr std::array<char, 256> make_ascii_lower_table() {
  std::array<char, 256> table{};
  for (int i = 0; i < 256; ++i) {
    table[i] = (i >= 'A' && i <= 'Z') ? static_cast<char>(i - 'A' + 'a')
                                      : static_cast<char>(i);
  }
  return table;
}

constexpr std::array<bool, 256> kAsciiAlnum = make_ascii_alnum_table();
constexpr std::array<char, 256> kAsciiLower = make_ascii_lower_table();
} // namespace

namespace game_develop_autopilot {

std::vector<std::string> Bm25Index::tokenize(const std::string &text) const {
  std::vector<std::string> tokens;
  tokens.reserve(text.size() / 6 + 1);
  std::string ascii_word;
  ascii_word.reserve(16);
  std::vector<std::string> cjk_chars;

  auto flush_ascii_word = [&]() {
    if (!ascii_word.empty()) {
      tokens.push_back(std::move(ascii_word));
      ascii_word.clear();
    }
  };
  auto flush_cjk_bigrams = [&]() {
    for (size_t i = 0; i + 1 < cjk_chars.size(); ++i) {
      tokens.push_back(cjk_chars[i] + cjk_chars[i + 1]);
    }
    cjk_chars.clear();
  };

  size_t i = 0;
  while (i < text.size()) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x80) {
      flush_cjk_bigrams();
      if (kAsciiAlnum[c]) {
        ascii_word.push_back(kAsciiLower[c]);
      } else {
        flush_ascii_word();
      }
      ++i;
      continue;
    }
    const size_t len = utf8_sequence_length(text, i);
    if (len == 0) {
      flush_ascii_word();
      flush_cjk_bigrams();
      ++i;
      continue;
    }
    if (is_cjk_codepoint(decode_utf8_codepoint(text, i, len))) {
      flush_ascii_word();
      cjk_chars.emplace_back(text, i, len);
    } else {
      flush_ascii_word();
      flush_cjk_bigrams();
    }
    i += len;
  }
  flush_ascii_word();
  flush_cjk_bigrams();
  return tokens;
}

std::shared_ptr<const Bm25Index::PreparedTokens> Bm25Index::prepare_tokens(
    const std::string &combined) {
  static std::mutex cache_mutex;
  static std::unordered_map<std::string,
                            std::shared_ptr<const PreparedTokens>>
      cache;
  {
    std::lock_guard<std::mutex> lock(cache_mutex);
    const auto found = cache.find(combined);
    if (found != cache.end()) {
      return found->second;
    }
  }
  auto prepared = std::make_shared<PreparedTokens>();
  prepared->tokens = tokenize(combined);
  std::vector<std::string> sorted_tokens = prepared->tokens;
  std::sort(sorted_tokens.begin(), sorted_tokens.end());
  for (const std::string &token : sorted_tokens) {
    if (!prepared->term_freq_sorted.empty() &&
        prepared->term_freq_sorted.back().first == token) {
      ++prepared->term_freq_sorted.back().second;
    } else {
      prepared->term_freq_sorted.emplace_back(token, 1);
      prepared->unique_tokens.push_back(token);
    }
  }
  std::shared_ptr<const PreparedTokens> snapshot = prepared;
  {
    std::lock_guard<std::mutex> lock(cache_mutex);
    const auto found = cache.find(combined);
    if (found != cache.end()) {
      return found->second;
    }
    if (cache.size() >= 512) {
      cache.clear();
    }
    cache.emplace(combined, snapshot);
  }
  return snapshot;
}

void Bm25Index::prepare_document(Document &doc, const std::string &combined) {
  doc.prepared = prepare_tokens(combined);
  doc.name_compact = compact_for_search(doc.name);
}
void Bm25Index::add_entry(const std::string &name,
                          const std::string &description,
                          const std::string &category,
                          const std::vector<std::string> &tags) {
  std::lock_guard<std::mutex> lock(mutex_);

  std::string combined = name + " " + description + " " + category;
  for (const auto &tag : tags) {
    combined += " " + tag;
  }

  Document doc;
  doc.name = name;
  doc.category = category;
  doc.tags = tags;
  prepare_document(doc, combined);

  docs_.push_back(std::move(doc));
  docs_size_.fetch_add(1, std::memory_order_relaxed);
}

std::vector<Bm25Result> Bm25Index::search(const SearchQuery &query) const {
  std::lock_guard<std::mutex> lock(mutex_);

  if (query.max_results <= 0) {
    return {};
  }

  if (docs_.empty()) {
    return {};
  }

  if (query.text.empty()) {
    if (!query.category && !query.tags) {
      return {};
    }
    std::vector<Bm25Result> results;
    for (const auto &doc : docs_) {
      if (query.category && doc.category != *query.category) {
        continue;
      }
      if (query.tags) {
        bool all_found = true;
        for (const auto &tag : *query.tags) {
          if (std::find(doc.tags.begin(), doc.tags.end(), tag) ==
              doc.tags.end()) {
            all_found = false;
            break;
          }
        }
        if (!all_found) {
          continue;
        }
      }
      results.push_back({doc.name, 0.0});
    }
    std::sort(results.begin(), results.end(),
              [](const Bm25Result &a, const Bm25Result &b) {
                return a.name < b.name;
              });
    if (static_cast<int>(results.size()) > query.max_results) {
      results.resize(static_cast<size_t>(query.max_results));
    }
    return results;
  }

  auto query_tokens = tokenize(query.text);
  if (query_tokens.empty()) {
    return {};
  }

  std::vector<size_t> candidates;
  for (size_t i = 0; i < docs_.size(); ++i) {
    const auto &doc = docs_[i];
    if (query.category && doc.category != *query.category) {
      continue;
    }
    if (query.tags) {
      bool all_found = true;
      for (const auto &tag : *query.tags) {
        if (std::find(doc.tags.begin(), doc.tags.end(), tag) ==
            doc.tags.end()) {
          all_found = false;
          break;
        }
      }
      if (!all_found) {
        continue;
      }
    }
    candidates.push_back(i);
  }

  if (candidates.empty()) {
    return {};
  }

  std::unordered_map<std::string, size_t> df;
  std::unordered_set<std::string> unique_query_tokens(query_tokens.begin(),
                                                      query_tokens.end());
  for (size_t idx : candidates) {
    const Document &doc = docs_[idx];
    for (const auto &qt : unique_query_tokens) {
      if (std::binary_search(doc.prepared->unique_tokens.begin(),
                             doc.prepared->unique_tokens.end(), qt)) {
        ++df[qt];
      }
    }
  }

  size_t N = candidates.size();

  std::vector<size_t> candidate_lengths;
  candidate_lengths.reserve(candidates.size());
  for (size_t idx : candidates) {
    candidate_lengths.push_back(docs_[idx].prepared->tokens.size());
  }
  const double avg_dl = bm25_average_document_length(candidate_lengths);

  const std::string query_compact = compact_for_search(query.text);

  std::vector<Bm25Result> results;
  results.reserve(candidates.size());
  for (size_t idx : candidates) {
    double score = compute_bm25(query_tokens, docs_[idx], N, df, avg_dl);

    if (!query_compact.empty()) {
      const std::string &name_compact = docs_[idx].name_compact;
      if (!name_compact.empty() &&
          name_compact.find(query_compact) != std::string::npos) {
        score += 2.0;
      }
    }
    if (score > 0.0) {
      results.push_back({docs_[idx].name, score});
    }
  }

  std::sort(results.begin(), results.end(),
            [](const Bm25Result &a, const Bm25Result &b) {
              if (a.score != b.score) {
                return a.score > b.score;
              }
              return a.name < b.name;
            });

  if (static_cast<int>(results.size()) > query.max_results) {
    results.resize(static_cast<size_t>(query.max_results));
  }

  return results;
}

void Bm25Index::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  docs_.clear();
  docs_size_.store(0, std::memory_order_relaxed);
}

void Bm25Index::replace_entries(const std::vector<Entry> &entries) {
  std::vector<Document> replacement(entries.size());
  auto build_one = [&](std::size_t index) {
    const Entry &entry = entries[index];
    std::string combined = entry.name + " " + entry.description + " " + entry.category;
    for (const auto &tag : entry.tags) {
      combined += " " + tag;
    }
    Document &doc = replacement[index];
    doc.name = entry.name;
    doc.category = entry.category;
    doc.tags = entry.tags;
    prepare_document(doc, combined);
  };
  unsigned workers = std::thread::hardware_concurrency();
  if (workers == 0) {
    workers = 4;
  }
  workers = std::min(workers, 8u);
  if (entries.size() < 64 || workers <= 1) {
    for (std::size_t i = 0; i < entries.size(); ++i) {
      build_one(i);
    }
  } else {
    std::exception_ptr first_error;
    std::mutex error_mutex;
    auto run_chunk = [&](unsigned worker) {
      try {
        for (std::size_t i = worker; i < entries.size(); i += workers) {
          build_one(i);
        }
      } catch (...) {
        std::lock_guard<std::mutex> lock(error_mutex);
        if (!first_error) {
          first_error = std::current_exception();
        }
      }
    };
    std::vector<std::thread> threads;
    try {
      for (unsigned w = 1; w < workers; ++w) {
        threads.emplace_back(run_chunk, w);
      }
    } catch (...) {
      for (std::thread &thread : threads) {
        if (thread.joinable()) {
          thread.join();
        }
      }
      throw;
    }
    run_chunk(0);
    for (std::thread &thread : threads) {
      thread.join();
    }
    if (first_error) {
      std::rethrow_exception(first_error);
    }
  }
  std::lock_guard<std::mutex> lock(mutex_);
  docs_ = std::move(replacement);
  docs_size_.store(docs_.size(), std::memory_order_relaxed);
}

size_t Bm25Index::size() const {
  return docs_size_.load(std::memory_order_relaxed);
}

double Bm25Index::compute_bm25(
    const std::vector<std::string> &query_tokens, const Document &doc,
    size_t total_docs,
    const std::unordered_map<std::string, size_t> &df,
    double avg_dl) const {
  if (total_docs == 0) {
    return 0.0;
  }

  double doc_len = static_cast<double>(doc.prepared->tokens.size());


  double score = 0.0;
  for (const auto &qt : query_tokens) {
    auto df_it = df.find(qt);
    if (df_it == df.end() || df_it->second == 0) {
      continue;
    }

    double idf = std::log(1.0 + (static_cast<double>(total_docs) -
                                 static_cast<double>(df_it->second) + 0.5) /
                                    (static_cast<double>(df_it->second) + 0.5));

    int f_i = 0;
    const auto &term_freq = doc.prepared->term_freq_sorted;
    const auto tf_it = std::lower_bound(
        term_freq.begin(), term_freq.end(), qt,
        [](const std::pair<std::string, int> &entry,
           const std::string &value) { return entry.first < value; });
    if (tf_it != term_freq.end() && tf_it->first == qt) {
      f_i = tf_it->second;
    }
    if (f_i == 0) {
      continue;
    }

    double numerator = static_cast<double>(f_i) * (K1 + 1.0);
    double denominator =
        static_cast<double>(f_i) + K1 * (1.0 - B + B * doc_len / avg_dl);
    score += idf * numerator / denominator;
  }

  return score;
}

} // namespace game_develop_autopilot
