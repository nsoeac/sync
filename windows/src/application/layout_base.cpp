#include "layout_base.hpp"

namespace layout {

Fixed::Fixed(uint32_t value) : value{ value } {}

void Layout::set_pos(const Vec2I32 &pos) {
    pos_ = pos;
    dirty_pos_ = false;
}

void Layout::set_dims(const Vec2U32 &dims) {
    set_width(dims.x);
    set_height(dims.y);
}

void Layout::set_width(uint32_t width) {
    dims_.x = width;
    dirty_width_ = false;
}

void Layout::set_height(uint32_t height) {
    dims_.y = height;
    dirty_height_ = false;
}

Vec2I32 Layout::pos() const {
    return pos_;
}

Vec2U32 Layout::dims() const {
    return dims_;
}

uint32_t Layout::width() const {
    return dims_.x;
}

uint32_t Layout::height() const {
    return dims_.y;
}

void Layout::reset() {
    dirty_width_ = true;
    dirty_height_ = true;
    dirty_pos_ = true;
}

bool Layout::dirty() const {
    return dirty_dims() || dirty_pos();
}

bool Layout::dirty_pos() const {
    return dirty_pos_;
}

bool Layout::dirty_dims() const {
    return dirty_width() || dirty_height();
}

bool Layout::dirty_width() const {
    return dirty_width_;
}

bool Layout::dirty_height() const {
    return dirty_height_;
}

RectI32 Layout::rect() const {
    RectI32 rect;
    rect.left = pos_.x + margin;
    rect.top = pos_.y + margin;
    rect.right = pos_.x + dims_.x - margin;
    rect.bottom = pos_.y + dims_.y - margin;
    return rect;
}

uint32_t Layout::inner_width() const {
    return width() - (margin + padding) * 2;
}

uint32_t Layout::inner_height() const {
    return height() - (margin + padding) * 2;
}

bool grow_or_fit(const Sizing &sizing) {
    auto overloads = Overloads{
        [](const Grow &) { return true; },
        [](const Fixed &) { return true; },
        [](const auto &) { return false; }
    };
    return std::visit(overloads, sizing);
}

}