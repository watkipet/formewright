<?xml version="1.0" encoding="UTF-8"?>
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:svg="http://www.w3.org/2000/svg" exclude-result-prefixes="#all">
  <xsl:output method="xml"/>
  <xsl:mode on-no-match="shallow-copy"/>

  <xsl:template match="/svg:svg[@viewBox][ends-with(@width, '%') or ends-with(@height, '%')]">
    <xsl:variable name="viewBox" select="tokenize(normalize-space(@viewBox), '[ ,]+')"/>
    <xsl:copy>
      <xsl:copy-of select="@* except (@width, @height)"/>
      <xsl:attribute name="width" select="$viewBox[3]"/>
      <xsl:attribute name="height" select="$viewBox[4]"/>
      <xsl:apply-templates/>
    </xsl:copy>
  </xsl:template>

  <!-- Mermaid emits empty placeholder rectangles; SVG 1.1 requires explicit dimensions. -->
  <xsl:template match="svg:rect[not(@width or @height)][not(matches(@style, '(^|;)\s*(width|height)\s*:'))]"/>

  <!-- Batik uses SVG 1.1 filters. Express the SVG 2 drop shadow as primitives. -->
  <xsl:template match="svg:feDropShadow">
    <svg:feGaussianBlur in="SourceAlpha" stdDeviation="{(@stdDeviation, 2)[1]}" result="shadowBlur"/>
    <svg:feOffset in="shadowBlur" dx="{(@dx, 2)[1]}" dy="{(@dy, 2)[1]}" result="shadowOffset"/>
    <svg:feFlood flood-color="{(@flood-color, 'black')[1]}" flood-opacity="{(@flood-opacity, 1)[1]}"
      result="shadowPaint"/>
    <svg:feComposite in="shadowPaint" in2="shadowOffset" operator="in" result="shadow"/>
    <svg:feMerge>
      <svg:feMergeNode in="shadow"/>
      <svg:feMergeNode in="SourceGraphic"/>
    </svg:feMerge>
  </xsl:template>
</xsl:stylesheet>
