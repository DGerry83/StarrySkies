#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace StarrySkies
{
    struct Vector3
    {
        float X = 0.0F;
        float Y = 0.0F;
        float Z = 0.0F;

        constexpr Vector3() noexcept = default;
        constexpr Vector3(float x, float y, float z) noexcept : X(x), Y(y), Z(z) {}

        bool IsFinite() const noexcept
        {
            return std::isfinite(X) && std::isfinite(Y) && std::isfinite(Z);
        }

        constexpr float Dot(const Vector3& other) const noexcept
        {
            return X * other.X + Y * other.Y + Z * other.Z;
        }

        constexpr float LengthSquared() const noexcept { return Dot(*this); }

        float Length() const noexcept
        {
            return static_cast<float>(std::sqrt(
                static_cast<double>(X) * X + static_cast<double>(Y) * Y + static_cast<double>(Z) * Z));
        }

        constexpr Vector3 operator-() const noexcept { return Vector3{-X, -Y, -Z}; }
        constexpr Vector3 operator+(const Vector3& other) const noexcept { return Vector3{X + other.X, Y + other.Y, Z + other.Z}; }
        constexpr Vector3 operator-(const Vector3& other) const noexcept { return Vector3{X - other.X, Y - other.Y, Z - other.Z}; }
        constexpr Vector3 operator*(float scalar) const noexcept { return Vector3{X * scalar, Y * scalar, Z * scalar}; }
        constexpr Vector3 operator/(float scalar) const noexcept { return Vector3{X / scalar, Y / scalar, Z / scalar}; }

        Vector3& operator+=(const Vector3& other) noexcept
        {
            X += other.X;
            Y += other.Y;
            Z += other.Z;
            return *this;
        }

        Vector3& operator-=(const Vector3& other) noexcept
        {
            X -= other.X;
            Y -= other.Y;
            Z -= other.Z;
            return *this;
        }

        Vector3& operator*=(float scalar) noexcept
        {
            X *= scalar;
            Y *= scalar;
            Z *= scalar;
            return *this;
        }

        Vector3& operator/=(float scalar) noexcept
        {
            X /= scalar;
            Y /= scalar;
            Z /= scalar;
            return *this;
        }

        bool operator==(const Vector3&) const = default;
    };

    constexpr Vector3 operator*(float scalar, const Vector3& value) noexcept
    {
        return value * scalar;
    }

    struct Color3
    {
        float R = 0.0F;
        float G = 0.0F;
        float B = 0.0F;

        constexpr Color3() noexcept = default;
        constexpr Color3(float r, float g, float b) noexcept : R(r), G(g), B(b) {}

        bool IsFinite() const noexcept
        {
            return std::isfinite(R) && std::isfinite(G) && std::isfinite(B);
        }

        bool operator==(const Color3&) const = default;
    };

    struct EulerDegrees
    {
        float X = 0.0F;
        float Y = 0.0F;
        float Z = 0.0F;

        constexpr EulerDegrees() noexcept = default;
        constexpr EulerDegrees(float x, float y, float z) noexcept : X(x), Y(y), Z(z) {}

        bool IsFinite() const noexcept
        {
            return std::isfinite(X) && std::isfinite(Y) && std::isfinite(Z);
        }

        bool operator==(const EulerDegrees&) const = default;
    };

    struct Mat4
    {
        std::array<float, 16> Values{};

        constexpr float& operator[](std::size_t index) noexcept { return Values[index]; }
        constexpr const float& operator[](std::size_t index) const noexcept { return Values[index]; }

        bool operator==(const Mat4&) const = default;
    };

    struct ClipPosition
    {
        float X = 0.0F;
        float Y = 0.0F;
        float Z = 0.0F;
        float W = 0.0F;

        bool operator==(const ClipPosition&) const = default;
    };

    constexpr ClipPosition TransformPoint(Vector3 point, Mat4 matrix) noexcept
    {
        return ClipPosition{
            matrix[0] * point.X + matrix[1] * point.Y + matrix[2] * point.Z + matrix[3],
            matrix[4] * point.X + matrix[5] * point.Y + matrix[6] * point.Z + matrix[7],
            matrix[8] * point.X + matrix[9] * point.Y + matrix[10] * point.Z + matrix[11],
            matrix[12] * point.X + matrix[13] * point.Y + matrix[14] * point.Z + matrix[15]};
    }
}
