// TwoDS - Container.
#include "two/container.h"
#include <cstring>

namespace two {

uint32_t Container::worldCounter_ = 1;
void (*g_onContainerDestroyed)(Container*) = nullptr;

Container::Container() {
    position = Point(0, 0);
    scale = Point(1, 1);
    pivot = Point(0, 0);
    skew = Point(0, 0);
    for (int i = 0; i < 9; i++) tcache_[i] = 0x7FC00001u;  // NaN pattern: first frame composes
}

Container::~Container() {
    if (g_onContainerDestroyed) g_onContainerDestroyed(this);
    // a parent owns its children
    for (Container* c : children) {
        c->parent = nullptr;
        delete c;
    }
    children.clear();
    if (parent) {
        Container* p = parent;
        parent = nullptr;
        auto& v = p->children;
        for (size_t i = v.size(); i-- > 0;)  // usually the last child
            if (v[i] == this) {
                v.erase(v.begin() + (long)i);
                break;
            }
    }
    if (mask_) mask_->maskUsers_--;
    delete hitArea_;
}

Container* Container::addChildAt(Container* child, int index) {
    if (!child || child == this) return child;
    if (child->parent) child->parent->removeChild(child);
    if (index < 0) index = 0;
    if (index > (int)children.size()) index = (int)children.size();
    children.insert(children.begin() + index, child);
    child->parent = this;
    child->parentWorldId_ = 0;
    onChildrenChange();
    if (child->hasListener(eventType("added"))) child->emit("added");
    return child;
}

Container* Container::removeChild(Container* child) {
    for (size_t i = children.size(); i-- > 0;)
        if (children[i] == child) return removeChildAt((int)i);
    return nullptr;
}

Container* Container::removeChildAt(int index) {
    if (index < 0 || index >= (int)children.size()) return nullptr;
    Container* c = children[index];
    children.erase(children.begin() + index);
    c->parent = nullptr;
    c->parentWorldId_ = 0;
    onChildrenChange();
    if (c->hasListener(eventType("removed"))) c->emit("removed");
    return c;
}

std::vector<Container*> Container::removeChildren(int begin, int end) {
    if (end < 0 || end > (int)children.size()) end = (int)children.size();
    std::vector<Container*> out;
    if (begin < 0) begin = 0;
    if (begin >= end) return out;
    out.assign(children.begin() + begin, children.begin() + end);
    children.erase(children.begin() + begin, children.begin() + end);
    for (Container* c : out) {
        c->parent = nullptr;
        c->parentWorldId_ = 0;
    }
    onChildrenChange();
    return out;
}

void Container::destroyChildren() {
    std::vector<Container*> v;
    v.swap(children);
    for (Container* c : v) {
        c->parent = nullptr;
        delete c;
    }
    onChildrenChange();
}

int Container::getChildIndex(const Container* child) const {
    for (size_t i = 0; i < children.size(); i++)
        if (children[i] == child) return (int)i;
    return -1;
}

void Container::setChildIndex(Container* child, int index) {
    int cur = getChildIndex(child);
    if (cur < 0 || index < 0 || index >= (int)children.size() || cur == index) return;
    children.erase(children.begin() + cur);
    children.insert(children.begin() + index, child);
    onChildrenChange();
}

void Container::swapChildren(Container* a, Container* b) {
    int ia = getChildIndex(a), ib = getChildIndex(b);
    if (ia < 0 || ib < 0) return;
    children[ia] = b;
    children[ib] = a;
    onChildrenChange();
}

Container* Container::getChildByLabel(const std::string& l, bool deep) const {
    for (Container* c : children)
        if (c->label == l) return c;
    if (deep)
        for (Container* c : children)
            if (Container* r = c->getChildByLabel(l, true)) return r;
    return nullptr;
}

void Container::sortChildren() {
    // stable insertion sort: children are usually nearly sorted, no allocation
    size_t n = children.size();
    for (size_t i = 1; i < n; i++) {
        Container* c = children[i];
        int32_t z = c->zIndex;
        size_t j = i;
        while (j > 0 && children[j - 1]->zIndex > z) {
            children[j] = children[j - 1];
            j--;
        }
        children[j] = c;
    }
}

void Container::destroy(const DestroyOptions& o) {
    if (parent) parent->removeChild(this);
    _destroyContent(o);
    if (o.texture || o.textureSource)
        for (Container* c : children) c->_destroyContent(o);
    delete this;
}

void Container::setMask(Container* m, bool inverse) {
    maskInverse_ = m ? inverse : false;
    if (mask_ == m) return;
    if (mask_) mask_->maskUsers_--;
    mask_ = m;
    if (mask_) mask_->maskUsers_++;
}

void Container::setHitArea(Shape* s) {
    if (hitArea_ == s) return;
    delete hitArea_;
    hitArea_ = s;
}

void Container::composeLocal() {
    std::memcpy(tcache_, &position, sizeof(tcache_));
    if (rotation != rotCache_ || skew.x != skewXCache_ || skew.y != skewYCache_) {
        rotCache_ = rotation;
        skewXCache_ = skew.x;
        skewYCache_ = skew.y;
        if (skew.x == 0 && skew.y == 0) {
            float s = std::sin(rotation), c = std::cos(rotation);
            cx_ = c; sx_ = s; cy_ = -s; sy_ = c;
        } else {
            cx_ = std::cos(rotation + skew.y);
            sx_ = std::sin(rotation + skew.y);
            cy_ = -std::sin(rotation - skew.x);
            sy_ = std::cos(rotation - skew.x);
        }
    }
    Matrix& lt = localTransform;
    lt.a = cx_ * scale.x;
    lt.b = sx_ * scale.x;
    lt.c = cy_ * scale.y;
    lt.d = sy_ * scale.y;
    lt.tx = position.x - (pivot.x * lt.a + pivot.y * lt.c);
    lt.ty = position.y - (pivot.x * lt.b + pivot.y * lt.d);
}

void Container::updateTransform() {
    if (parent) {
        parent->updateTransform();
        _updateWorld(parent->worldTransform, parent->worldId_);
    } else {
        // a root: world = local (id 1 is reserved for "no parent")
        _updateWorld(Matrix::IDENTITY, 1);
    }
}

Container* Container::root() {
    Container* c = this;
    while (c->parent) c = c->parent;
    return c;
}

void Container::addBoundsRecursive(Bounds& b, const Matrix& m, bool includeSelfMask) {
    if (!visible) return;
    if (!includeSelfMask && maskUsers_ > 0) return;
    _addOwnBounds(b, m);
    for (Container* c : children) {
        if (!c->visible) continue;
        // child matrix computed on the fly: no cache is touched
        Matrix local;
        if (std::memcmp(c->tcache_, &c->position, sizeof(c->tcache_)) == 0) {
            local = c->localTransform;
        } else {
            local.setTransform(c->position.x, c->position.y, c->pivot.x, c->pivot.y, c->scale.x, c->scale.y, c->rotation,
                               c->skew.x, c->skew.y);
        }
        Matrix cm;
        Matrix::multiply(m, local, cm);
        c->addBoundsRecursive(b, cm, false);
    }
}

Rectangle Container::getBounds() {
    updateTransform();
    Bounds b;
    addBoundsRecursive(b, worldTransform, true);
    return b.rectangle();
}

Rectangle Container::getLocalBounds() {
    Bounds b;
    addBoundsRecursive(b, Matrix::IDENTITY, true);
    return b.rectangle();
}

float Container::width() { return std::fabs(scale.x) * getLocalBounds().width; }
float Container::height() { return std::fabs(scale.y) * getLocalBounds().height; }

void Container::setWidth(float w) {
    float lw = getLocalBounds().width;
    if (lw > 0) scale.x = (scale.x < 0 ? -w : w) / lw;
    else scale.x = 1;
}

void Container::setHeight(float h) {
    float lh = getLocalBounds().height;
    if (lh > 0) scale.y = (scale.y < 0 ? -h : h) / lh;
    else scale.y = 1;
}

Point Container::toGlobal(Point p) {
    updateTransform();
    return worldTransform.apply(p);
}

Point Container::toLocal(Point p, Container* from) {
    if (from) p = from->toGlobal(p);
    updateTransform();
    return worldTransform.applyInverse(p);
}

}  // namespace two
