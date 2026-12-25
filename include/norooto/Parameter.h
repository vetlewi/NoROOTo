/*!
 * \file Parameter.h
 * \brief Named strings (TNamed) and named numbers (TParameter), e.g. for metadata.
 */

#ifndef NOROOTO_PARAMETER_H
#define NOROOTO_PARAMETER_H

#include "norooto/Object.h"

#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>

namespace norooto {

//! A name and a title (ROOT's TNamed): a string stored under a name.
class TNamed : public Object {
public:
    TNamed(std::string name, std::string title) : name_(std::move(name)), title_(std::move(title)) {}

    [[nodiscard]] std::string ClassName() const override { return "TNamed"; }
    [[nodiscard]] std::string GetName() const override { return name_; }
    [[nodiscard]] std::string GetTitle() const override { return title_; }
    void SetName(std::string name) { name_ = std::move(name); }
    void SetTitle(std::string title) { title_ = std::move(title); }

private:
    void Stream(detail::Buffer &b) const override;

    std::string name_;
    std::string title_;
};

//! A named number (ROOT's TParameter<T>).
/*!
 * T is one of std::int64_t (TParameter<Long64_t>), std::int32_t
 * (TParameter<int>), double, float or bool: the types ROOT has dictionaries
 * for. Store other integers as std::int64_t.
 */
template <typename T>
class TParameter : public Object {
    static_assert(std::is_same_v<T, std::int64_t> || std::is_same_v<T, std::int32_t> || std::is_same_v<T, double> ||
                      std::is_same_v<T, float> || std::is_same_v<T, bool>,
                  "norooto::TParameter: use std::int64_t, std::int32_t, double, float or bool");

public:
    TParameter(std::string name, T value) : value(value), name_(std::move(name)) {}

    [[nodiscard]] std::string ClassName() const override;
    [[nodiscard]] std::string GetName() const override { return name_; }
    [[nodiscard]] std::string GetTitle() const override { return ""; }
    void SetName(std::string name) { name_ = std::move(name); }

    T value;

private:
    void Stream(detail::Buffer &b) const override;

    std::string name_;
};

extern template class TParameter<std::int64_t>;
extern template class TParameter<std::int32_t>;
extern template class TParameter<double>;
extern template class TParameter<float>;
extern template class TParameter<bool>;

} // namespace norooto

#endif // NOROOTO_PARAMETER_H
