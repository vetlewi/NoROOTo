#include "norooto/Parameter.h"

#include "norooto/Buffer.h"

#include "Streamers.h"

namespace norooto {

namespace {

// TObject bits ROOT sets on a TParameter with the default merge mode ('+'),
// as found in files ROOT writes.
constexpr std::uint32_t kParameterBits = 0x00200000;

} // namespace

void TNamed::Stream(Buffer &b) const { detail::StreamTNamed(b, name, title, 0); }

template <typename T>
std::string TParameter<T>::ClassName() const
{
    if constexpr (std::is_same_v<T, std::int64_t>)
        return "TParameter<Long64_t>";
    else if constexpr (std::is_same_v<T, std::int32_t>)
        return "TParameter<int>";
    else if constexpr (std::is_same_v<T, double>)
        return "TParameter<double>";
    else if constexpr (std::is_same_v<T, float>)
        return "TParameter<float>";
    else
        return "TParameter<bool>";
}

template <typename T>
void TParameter<T>::Stream(Buffer &b) const
{
    const auto start = b.StartObject(2);
    detail::StreamTObject(b, kParameterBits);
    b.WriteString(name);
    if constexpr (std::is_same_v<T, std::int64_t>)
        b.WriteI64(value);
    else if constexpr (std::is_same_v<T, std::int32_t>)
        b.WriteI32(value);
    else if constexpr (std::is_same_v<T, double>)
        b.WriteF64(value);
    else if constexpr (std::is_same_v<T, float>)
        b.WriteF32(value);
    else
        b.WriteBool(value);
    b.EndObject(start);
}

template class TParameter<std::int64_t>;
template class TParameter<std::int32_t>;
template class TParameter<double>;
template class TParameter<float>;
template class TParameter<bool>;

} // namespace norooto
