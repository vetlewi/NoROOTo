/*!
 * \file Tree.h
 * \brief ROOT trees (TTree) and ntuples (TNtuple), written entry by entry.
 */

#ifndef NOROOTO_TREE_H
#define NOROOTO_TREE_H

#include "norooto/Object.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace norooto {

class Directory;

namespace detail {

class TreeBranch;
class TreeLeaf;

// The elements of a std::vector whose type is known only where Branch() was called.
struct VectorView {
    const void *data;
    std::size_t size;
};
using VectorViewer = VectorView (*)(const void *vector);

// ROOT's leaf type code for an arithmetic type: 'I' for int32_t, 'D' for double, ...
template <typename T>
constexpr char LeafCode()
{
    static_assert(std::is_arithmetic_v<T>, "norooto::TTree::Branch: unsupported type");
    if constexpr (std::is_same_v<T, bool>)
        return 'O';
    else if constexpr (std::is_same_v<T, float>)
        return 'F';
    else if constexpr (std::is_same_v<T, double>)
        return 'D';
    else if constexpr (std::is_floating_point_v<T>)
        static_assert(sizeof(T) == 0, "norooto::TTree::Branch: long double is not supported");
    else if constexpr (sizeof(T) == 1)
        return std::is_signed_v<T> ? 'B' : 'b';
    else if constexpr (sizeof(T) == 2)
        return std::is_signed_v<T> ? 'S' : 's';
    else if constexpr (sizeof(T) == 4)
        return std::is_signed_v<T> ? 'I' : 'i';
    else if constexpr (sizeof(T) == 8)
        return std::is_signed_v<T> ? 'L' : 'l';
    return 0;
}

// The leaf type code and fixed dimensions ("[4][2]") of T, its arrays and std::arrays.
template <typename T>
struct LeafShape {
    static constexpr char code = LeafCode<T>();
    static std::string Dimensions() { return ""; }
};

template <typename T, std::size_t N>
struct LeafShape<T[N]> {
    static constexpr char code = LeafShape<T>::code;
    static std::string Dimensions() { return "[" + std::to_string(N) + "]" + LeafShape<T>::Dimensions(); }
};

template <typename T, std::size_t N>
struct LeafShape<std::array<T, N>> {
    static_assert(sizeof(std::array<T, N>) == N * sizeof(T), "std::array with padding");
    static constexpr char code = LeafShape<T>::code;
    static std::string Dimensions() { return "[" + std::to_string(N) + "]" + LeafShape<T>::Dimensions(); }
};

template <typename T>
struct IsVector : std::false_type {};
template <typename T>
struct IsVector<std::vector<T>> : std::true_type {};

} // namespace detail

//! A ROOT tree (TTree) whose branches are filled from variables, as in ROOT.
/*!
 * Create it with Directory::MakeTree() or File::MakeTree(); the directory owns
 * it. Describe each branch by the address of a variable, then call Fill() once
 * per entry: Fill() copies the current values. Full baskets are written to the
 * file as they fill; the tree itself is written when the file closes (or with
 * Write()).
 *
 * \code
 * auto &tree = file.MakeTree("events", "Events");
 * int mult;
 * double energy[64];
 * tree.Branch("mult", &mult);                                  // mult/I
 * tree.Branch("energy", energy, "energy[mult]/D");             // ROOT leaf list
 * for (...) { mult = ...; tree.Fill(); }
 * \endcode
 *
 * Each branch holds one leaf, described by a ROOT leaf list "name[dims]/T":
 *  - T is one of B b S s I i L l F D O C: signed and unsigned 8, 16, 32 and
 *    64-bit integers, float, double, bool, and C for a null-terminated string;
 *  - dims are fixed sizes, "x[8]/I", "x[4][2]/D", and the first may be the name
 *    of an integer leaf filled earlier in the same tree, "x[n]/D", "x[n][8]/i",
 *    whose value at Fill() gives the number of elements.
 *
 * A std::vector of numbers, bool or std::string is a branch of its own kind, as
 * in ROOT; see the typed Branch().
 *
 * Leaf lists of several leaves ("a/I:b/D") and class branches are not supported.
 */
class TTree : private Object {
public:
    //! ROOT's default basket size in bytes.
    static constexpr int kDefaultBasketSize = 32000;

    ~TTree() override;
    TTree(const TTree &) = delete;
    TTree &operator=(const TTree &) = delete;

    //! Add a branch described by a ROOT leaf list, e.g. "x[n]/D" (see the class description).
    /*!
     * address points to the first value; it must stay valid until the last Fill().
     * \throws std::invalid_argument for leaf lists NoROOTo cannot write.
     * \throws std::logic_error after the first Fill().
     */
    void Branch(const std::string &name, const void *address, const std::string &leaflist,
                int basket_size = kDefaultBasketSize);

    //! Add a branch for a variable, an array, std::array or std::vector of numbers, or a std::string.
    /*!
     * The leaf type follows from T: int32_t gives "name/I", double[4][2] gives
     * "name[4][2]/D", std::array<uint16_t, 8> gives "name[8]/s". A std::string is
     * stored as a C string ("name/C"); it must not contain null characters.
     *
     * A std::vector of numbers, bool or std::string is stored as ROOT stores one
     * (std::vector<int8_t> as vector<char>, int64_t as Long64_t). Pass the address of
     * the vector itself; it may be resized between entries.
     *
     * Pass the address of the whole array (&array): an array decays to a pointer
     * to its first element, which is a branch for that element alone.
     */
    template <typename T>
    void Branch(const std::string &name, const T *address, int basket_size = kDefaultBasketSize)
    {
        if constexpr (std::is_same_v<T, std::string>) {
            AddBranch(name, address, name + "/C", basket_size, true, "");
        } else if constexpr (detail::IsVector<T>::value) {
            using V = typename T::value_type;
            if constexpr (std::is_same_v<V, std::string>) {
                AddVectorBranch(name, address, 'C', nullptr, basket_size);
            } else if constexpr (std::is_same_v<V, bool>) {
                AddVectorBranch(name, address, 'O', nullptr, basket_size); // packed: it has no data()
            } else {
                AddVectorBranch(name, address, detail::LeafCode<V>(),
                                [](const void *vector) -> detail::VectorView {
                                    const auto &v = *static_cast<const T *>(vector);
                                    return {v.data(), v.size()};
                                },
                                basket_size);
            }
        } else {
            using Shape = detail::LeafShape<T>;
            AddBranch(name, address, name + Shape::Dimensions() + "/" + Shape::code, basket_size, false, "");
        }
    }

    //! Store one entry: the current value of every branch.
    void Fill();

    //! Write the baskets filled so far and the tree, as a new cycle.
    /*!
     * Not needed: the file writes its trees when it closes. Writing earlier
     * makes the entries so far readable if the program is stopped before then.
     * Each call adds a cycle of the tree to the file (readers use the highest).
     */
    void Write();

    [[nodiscard]] std::string GetName() const override { return name_; }
    [[nodiscard]] std::string GetTitle() const override { return title_; }
    [[nodiscard]] std::int64_t GetEntries() const { return entries_; }
    [[nodiscard]] std::size_t GetNbranches() const { return branches_.size(); }

protected:
    TTree(Directory &directory, std::string name, std::string title);

    // The TTree part of the object (TNtuple streams it as its base class).
    void StreamTree(detail::Buffer &b) const;

    // title: of the branch; empty for the leaf list, as TTree::Branch() does.
    void AddBranch(const std::string &name, const void *address, const std::string &leaflist, int basket_size,
                   bool std_string, const std::string &title);

private:
    // code: of the elements, as in a leaf list; 'C' for std::string.
    // view: gives the elements; null for bool and std::string.
    void AddVectorBranch(const std::string &name, const void *address, char code, detail::VectorViewer view,
                         int basket_size);
    // Throw unless a branch may be added with this name and leaf.
    void CheckBranch(const std::string &name, const std::string &leaf, const void *address, int basket_size) const;
    void MakeBranch(const std::string &name, const std::string &title, std::unique_ptr<detail::TreeLeaf> leaf,
                    int basket_size);

    friend class Directory;
    friend class File;

    [[nodiscard]] std::string ClassName() const override { return "TTree"; }
    void Stream(detail::Buffer &b) const override { StreamTree(b); }

    void WriteBasket(detail::TreeBranch &branch);
    void WriteTree();
    [[nodiscard]] bool Unsaved() const { return !saved_; }

    Directory &directory_;
    std::string name_;
    std::string title_;
    std::vector<std::unique_ptr<detail::TreeBranch>> branches_;
    std::int64_t entries_ = 0;
    std::int64_t tot_bytes_ = 0;
    std::int64_t zip_bytes_ = 0;
    bool saved_ = false;
};

//! A ROOT ntuple (TNtuple): a tree of float columns.
/*!
 * Create it with Directory::MakeNtuple() or File::MakeNtuple(), naming its
 * columns separated by colons ("x:y:z"), then fill one row at a time.
 */
class TNtuple : public TTree {
public:
    using TTree::Fill;

    //! Fill one row from GetNvar() values.
    void Fill(const float *values);

    //! Fill one row; there must be GetNvar() values.
    void Fill(std::initializer_list<float> values);

    //! Fill one row, e.g. Fill(x, y, z); there must be GetNvar() values.
    template <typename... V,
              typename = std::enable_if_t<(sizeof...(V) > 0) && (std::is_arithmetic_v<V> && ...)>>
    void Fill(V... values)
    {
        Fill({static_cast<float>(values)...});
    }

    [[nodiscard]] int GetNvar() const { return static_cast<int>(values_.size()); }

private:
    friend class Directory;

    TNtuple(Directory &directory, std::string name, std::string title, const std::string &varlist);

    [[nodiscard]] std::string ClassName() const override { return "TNtuple"; }
    void Stream(detail::Buffer &b) const override;

    std::vector<float> values_;
};

} // namespace norooto

#endif // NOROOTO_TREE_H
