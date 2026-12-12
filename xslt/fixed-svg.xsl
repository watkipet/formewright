<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:svg="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"
  exclude-result-prefixes="#all">
  <xsl:mode name="fixed-svg" on-no-match="fail"/>
  <xsl:key name="face" match="style/face" use="@id"/>
  <xsl:key name="run" match="content/run" use="@id"/>

  <xsl:template match="page" mode="fixed-svg">
    <svg xmlns="http://www.w3.org/2000/svg" width="{@width}pt" height="{@height}pt"
         viewBox="0 0 {@width} {@height}" role="img" aria-label="{@label}">
      <title><xsl:value-of select="@label"/></title>
      <xsl:apply-templates mode="fixed-svg"/>
    </svg>
  </xsl:template>

  <xsl:template match="place" mode="fixed-svg">
    <xsl:variable name="face" select="key('face', @face)"/>
    <text xmlns="http://www.w3.org/2000/svg" font-family="{$face/@family}, Formewright Unicode"
          font-size="{$face/@size}" fill="{$face/@color}" transform="{@transform}" xml:space="preserve"><xsl:copy-of select="$face/(@font-weight | @font-style | @fill-opacity)"/><tspan x="{@x}" y="{@y}"><xsl:value-of select="key('run', @ref)"/></tspan></text>
  </xsl:template>

  <xsl:template match="text()[not(normalize-space())]" mode="fixed-svg"/>

  <xsl:template match="svg:defs | svg:g | svg:clipPath | svg:path | svg:image" mode="fixed-svg">
    <xsl:element name="{local-name()}" namespace="http://www.w3.org/2000/svg">
      <xsl:apply-templates select="@*, node()" mode="fixed-svg"/>
    </xsl:element>
  </xsl:template>

  <xsl:template match="@id | @width | @height | @transform | @d | @opacity | @stroke-dasharray |
                       @stroke-linecap | @stroke-linejoin | @stroke-miterlimit | @stroke-width |
                       svg:image/@xlink:href" mode="fixed-svg">
    <xsl:copy/>
  </xsl:template>

  <xsl:template match="@fill | @stroke | @clip-path" mode="fixed-svg">
    <xsl:if test="not(matches(., '^(none|#[0-9a-fA-F]{3,8}|url\(#[A-Za-z0-9_.-]+\))$'))">
      <xsl:message terminate="yes">Unsupported fixed-page paint or clip reference: <xsl:value-of select="."/>.</xsl:message>
    </xsl:if>
    <xsl:copy/>
  </xsl:template>
</xsl:stylesheet>
